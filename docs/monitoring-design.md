# 감시 엔진 설계 (mtd.h v1 근거)

**상태** 2026-11-09 작성 · **확정** 2026-11-11 (`mtd.h` v1, §8)
**근거** `docs/poc/write-paths.md` (S1-10/11/12 실측)
**관련** `docs/plan.md` §2, `docs/sprints/sprint-1.md`

> 이 문서는 S1 PoC 결과를 바탕으로 감시 엔진의 구조와 공개 API를 정한다. 11-11 결정 사항은 §8.

## 1. 결정 요약

PoC로 확인된 사실 (`docs/poc/write-paths.md`):
- `mprotect`+SIGSEGV는 **프로세스 내부 쓰기만** 잡는다. 외부 변조 경로 `/proc/<pid>/mem`·`ptrace`는 보호를 무시하고 써지며 대상에 SIGSEGV가 나지 않는다.
- **섀도 복사+주기 검사**는 변조 경로와 무관하게 값 변화만으로 외부 변조 100/100을 200ms 내 탐지, 정상 변경 오탐 0.

**결정**
1. **감시 주력 = 섀도 복사 + 주기 검사.** 모든 감시 변수는 섀도 사본을 가지며, 검사 스레드가 주기적으로 실제값과 비교한다.
2. **`mprotect`+SIGSEGV = 보조 백엔드.** 프로세스 내부 쓰기(코드 주입 등) 탐지용. 기본 비활성, 옵션으로 켠다.
3. **플랫폼 의존 코드는 보조(mprotect)에만.** 주력(섀도)은 표준 C++/pthread만 쓰므로 OS 중립 → 향후 Windows 포팅 시 주력은 그대로.

## 2. 아키텍처

```
          게임 코드                         libmtd
   ┌───────────────────┐        ┌──────────────────────────────┐
   │ mtd_watch(&timer) │──등록─▶ │ 감시 테이블: {주소, 크기, 섀도,│
   │ mtd_begin("tick") │──구간─▶ │  태그, 규칙, 구간 플래그}      │
   │   timer++         │        │                               │
   │ mtd_end()         │──동기─▶ │ [예측] 구간 안 변화 규칙 검사   │
   │ mtd_event("input")│──사건─▶ │  + 섀도 동기화                 │
   └───────────────────┘        │                               │
                                │ 검사 스레드(주기 T):           │
   외부 변조 ─ /proc/mem ─┐      │ [행위] 구간 밖 실제≠섀도 탐지   │
            ─ ptrace ─────┴────▶ │  → 콜백 on_alert()            │
                                │                               │
                                │ (옵션) mprotect 백엔드:        │
                                │  내부 쓰기 SIGSEGV 포착        │
                                └──────────────────────────────┘
```

**탐지 2지점**
| 지점 | 시점 | 판단 | 탐지 종류 |
|---|---|---|---|
| `mtd_end` (동기) | 합법 구간 닫을 때 | 변화가 규칙에 맞나 | 예측 기반 (값) |
| 검사 스레드 (비동기, 주기 T) | 구간 밖 | 실제값 == 섀도인가 | 행위 기반 (타이밍) |

## 3. 공개 API (mtd.h v1)

`extern "C"`, 경계 밖으로 예외·STL 금지 (`docs/plan.md` §2 이식성 원칙).
**기준은 `libmtd/include/mtd.h`다.** v1 = v0 시그니처 + 11-11에 확정한 `mtd_unwatch`·`mtd_free`. 이 절과 헤더가 다르면 헤더가 맞다.

```c
#define MTD_OK   0
#define MTD_ERR (-1)
#define MTD_DEFAULT_PERIOD_MS 50u

typedef enum { MTD_KIND_BEHAVIOR = 0, MTD_KIND_PREDICTION = 1 } mtd_kind;

/* 탐지 알림 1건. 문자열 포인터는 콜백 반환 전까지만 유효 */
typedef struct {
    const char *name;      /* 감시 변수 이름 */
    mtd_kind    kind;      /* behavior | prediction */
    const char *rule;      /* 위반한 규칙/태그 식별자, 없으면 NULL */
    uint64_t    expected;  /* 기대값(섀도). 스칼라(≤8바이트)가 아니면 0 */
    uint64_t    actual;    /* 실제값. 스칼라가 아니면 0 */
    uint64_t    detect_ns; /* CLOCK_MONOTONIC */
} mtd_alert;

typedef void (*mtd_alert_cb)(const mtd_alert *alert, void *user);  /* 검사 스레드 문맥 */

typedef struct {
    unsigned     period_ms;       /* 검사 주기 T. 0이면 기본 50ms */
    int          enable_mprotect; /* 보조 백엔드 on/off. 기본 0 */
    mtd_alert_cb on_alert;        /* NULL이면 로그만 */
    void        *user;            /* 콜백에 그대로 전달 */
} mtd_config;

/* 생애주기 */
int   mtd_init(const char *rules_path, const mtd_config *cfg);
void  mtd_shutdown(void);

/* 감시 */
void *mtd_alloc(size_t size);       /* (선택) 보조 백엔드용 감시 전용 페이지 */
void  mtd_free(void *p);            /* 11-11 추가: mtd_alloc 영역 반환. 그 안의 감시는 먼저 mtd_unwatch */
int   mtd_watch(void *addr, size_t size, const char *name);  /* 등록 시 섀도 = 현재값 */
int   mtd_unwatch(void *addr);      /* 11-11 추가: 반환 후 검사 스레드는 addr를 더 읽지 않음(락 동기화).
                                       감시 메모리 해제 전 반드시 호출. 미등록 주소면 MTD_ERR.
                                       11-30 추가(S5-18): 지우기 직전 마지막 검사 — 아래 "감시 대상 수명" */

int   mtd_check(const void *addr);  /* 11-30 추가(S5-12): 판단 지점 검사 — 아래 메모 */

/* 합법 변경 구간 (RAII 래퍼는 mtd.hpp의 mtd::Scope) */
void  mtd_begin(const char *tag);   /* 이 구간 안 변화는 '합법' */
void  mtd_end(void);                /* 규칙 검사 후 섀도 동기화 */

/* 행위 판단용 사건 통지 */
void  mtd_event(const char *name);
```

> **`mtd_check` (11-16 PM 결정, 11-30 구현·S5-12)**: 사용 프로그램이 값을 읽어 판단하기 직전에 부르면 그 자리에서 실제값과 섀도를 비교한다. 열린 구간 밖에서 다르면 behavior alert(`rule`은 주기 검사와 같음, 콜백은 지금처럼 검사 스레드가 전달)를 내고 ack한다. 반환은 `MTD_OK`(같음, 또는 그 변수의 구간이 열려 있어 검사 안 함)·`MTD_CHANGED`(= 1, 다름)·`MTD_ERR`(초기화 전·미등록). 값을 되돌리지는 않는다(대응은 사용 프로그램 몫). C++ 래퍼는 `Session::check(var)`. 근거: 검사 사이에 바꿨다가 되돌리는 **일시 변조**는 주기 검사가 못 보지만, 효과를 내려면 게임이 그 값을 읽는 순간 변조값이 있어야 한다 → 판단 지점에서 비교하면 효과 있는 일시 변조는 잡힌다(§7 표). 구현은 해제 직전 마지막 검사(S5-18)와 같은 즉시 검사 경로를 쓴다. 호출 1회 비용은 미측정(S5-17).

**설계 메모**
- **검사 주기 T가 탐지 지연을 지배.** 주기 스윕(`docs/poc/period-sweep.md`) 결과 max 지연 ≈ T+5ms, CPU는 1000변수에도 0.06~0.21%로 무시 가능 → 제약은 지연. 목표 100ms를 2배 마진으로 지키는 **T = 50ms 확정**(max 54ms).
- 변수 크기: v1은 `uint64_t` 이하 스칼라 우선. 지뢰 배치(배열)·칸 상태(배열)는 **바이트 비교**(11-11 결정): 섀도에 배열 전체 사본을 두고 `memcmp`, 차이가 나면 요소별로 규칙 검사(`per_element_monotonic`). 해시는 alert의 `expected/actual` 표현이 필요할 때만 계산. 배열 검사 오버헤드: 480바이트 1회 13.3ns, 게임 구성(배열 2개 포함) 검사 CPU 0.04%로 배열 없을 때와 차이 없음(`docs/poc/array-compare.md`, 11-16 측정).
- 감시 대상 수명(11-11 결정): 감시 메모리가 재할당되는 프로그램을 지원한다. 사용자는 해제 직전 `mtd_unwatch`, 새 영역 할당 직후 `mtd_watch`를 부른다. 지뢰찾기는 판마다 `GameState`를 새로 할당한다(PR #10).
- **해제 직전 마지막 검사(11-30, S5-18)**: `mtd_unwatch`와 `mtd_free`(영역 안 감시 정리)는 지우기 직전에 검사 스레드와 같은 구간 밖 비교를 한 번 한다. 바뀌었으면 behavior alert(`rule` = `allowed_in_tags`/`immutable`)를 큐에 넣고 검사 스레드가 전달한다. 열린 구간 안에서 지우는 변수는 검사하지 않는다(그 구간의 변화는 합법이고, 예측 검사는 `mtd_end`에서만 한다). 근거: 1차 변조 채점에서 `V-game_state` FN 56건이 모두 쓰기 뒤 44ms 안에 판이 해제돼 다음 주기 검사 전에 감시가 풀린 것이었다(`docs/results/2026-11-30_tamper.md`). 수정 후 `V-game_state` 50/50(시드 2 × 150초, 짧은 확인), 정상 플레이 alert 0. `mtd_shutdown`은 마지막 검사 없이 지운다(프로그램 종료 경로).
- 콜백은 검사 스레드에서 호출 → 사용자 콜백 안에서 무거운 작업 금지 (문서화).

## 4. 탐지 로직

> **S2-13 수정 (11-13)**: 아래 의사코드의 `needs_event and recent_event` 수용 분기는 쓰지 않는다. `required_event`는 구간 게이트로만 쓴다: 구간 밖 변화는 항상 behavior alert, 구간 안 변화는 `mtd_end`에서 사건 유무를 확인한다. 자세한 내용은 `docs/rules-format.md` "S2-13 결정".
>
> **구현 메모 (S2-12)**: `mtd_begin`은 변수를 구간 안으로 넣기 직전에 실제값과 섀도를 한 번 비교한다. 지난 검사 이후 구간 밖에서 바뀐 값(변조)을 구간이 합법으로 덮지 않게 하려는 것이다. 다르면 behavior alert를 내고 ack한다. `mtd_end`에서 난 alert는 큐에 넣었다가 검사 스레드가 전달한다(콜백은 항상 검사 스레드 문맥).

의사코드:
```
검사 스레드 (매 T ms):
  for v in watched:
    a = read_actual(v)
    if a != v.shadow:
      if v.in_window:            # 합법 구간 안 → mtd_end가 검사/동기화 담당
        continue
      elif v.needs_event and recent_event(v.event, within=T):
        v.shadow = a             # 사건 직후 합법 변경 → 수용
      else:
        alert(behavior, v, a)    # 구간 밖 변화 = 타이밍 위반
        v.shadow = a             # ack (다음 변화까지 재알림 억제)

mtd_end():
  for v changed in this window:
    if not rule_ok(v.tag, v.shadow, read_actual(v)):
      alert(prediction, v, ...)  # 값 위반
    v.shadow = read_actual(v)    # 동기화
  v.in_window = false
```

## 5. 변수별 적용 (핵심 게임 변수 6종 + 일관성 메타데이터)

| 변수 | 합법 변경 | 탐지 방식 |
|---|---|---|
| 타이머 | `tick` 구간 안 +1 | 구간 밖 변화 = 행위 / +1 아님 = 예측 |
| 지뢰 배치 | 첫 클릭 후 불변 (구간 없음). **배치 직후부터 감시**(11-11 결정) — 배치 전 0 → 배치값 변화는 감시 밖 | **어떤 변화든 행위 위반** (섀도 고정) |
| 칸 상태 | `input` 사건 직후 `reveal` 구간 안 (`docs/interface.md` §1) | 사건 없이 변화 = 행위 / 열린 칸이 닫힘 = 예측 |
| 남은 지뢰 | 깃발 구간 안 ±1 | 구간 밖 = 행위 / ±1 아님 = 예측 |
| 열린 칸 수 | 칸 여는 구간 안, 단조 증가 | 구간 밖 / 감소 = 위반 |
| 게임 상태 | 승패 판정(`win-check`) 구간 안. 게임 코드는 칸 열기(`reveal`)와 승패 대입을 다른 구간으로 분리(11-11 결정) | 구간 밖 '승리'·'패배' = 행위. 승리 시 `cells_opened == safe_cells` 교차 검사 |
| `safe_cells` | 판 생성 때 정해지고 불변. 승리 일관성 검사 기준 | 어떤 변경이든 behavior/prediction 위반 |

## 6. 플랫폼 격리 (Windows 고려)

지원 플랫폼은 **Linux**(계획서 §머리말). Windows는 개발 시 Docker/VM으로 통일. 단, 코드는 아래로 분리해 포팅 비용을 낮춘다:
- **주력(섀도·검사 스레드·규칙·콜백)**: 표준 C++17 + pthread → OS 중립.
- **보조(mprotect 백엔드)**: `libmtd/src/backend_mprotect_posix.c` 로 격리. Windows면 `VirtualProtect`+VEH로 대체 구현 가능하게 인터페이스만 공유.
- `mtd_alloc`도 백엔드 뒤로 (POSIX `mmap` / Windows `VirtualAlloc`).

## 7. 한계

- 합법 구간이 **열린 순간** 끼어드는 변조는 `mtd_end` 동기화가 오염값을 수용할 수 있음 → 구간을 최소화하고 `mtd_end` 규칙 검사로 2차 방어. 완전 차단 아님 (은닉형, 계획서에서 한계로 보고 대상).
- 섀도는 **값 변화**만 본다. 정상 범위의 값으로 바꾸고 타이밍도 합법 구간에 맞춘 변조는 못 잡음 → 한계로 측정·보고.
- `ptrace` 변조는 대상을 멈춤 → 검사 스레드도 멈춤. 탐지는 재개 후 다음 주기. (지연 측정은 `/proc/mem` 기준)
- **일시 변조**(검사 사이에 바꿨다가 되돌리기)는 주기 검사가 못 본다. 탐지율 ≈ 유지 시간/T. `mtd_event`는 비교를 안 하므로 도움이 안 되고, 사이에 그 변수의 `mtd_begin`이 열리거나 사용 프로그램이 `mtd_check`(S5-12)를 부를 때만 잡힌다. 그래서 게임이 판단하는 지점에 `mtd_check`를 넣으면 **효과 있는** 일시 변조는 잡힌다(게임에 적용은 S5-05, 선택). 측정(`libmtd/tests/test_limits.cpp`, T = 50ms, 프로세스 안 쓰기로 흉내, 2026-11-16 Docker 1회):

  | 유지 시간 | 1ms | 10ms | 25ms | 40ms | 100ms | 1ms + 사이에 `mtd_event` | 0ms + 사이에 `mtd_begin` | 1ms + 사이에 `mtd_check` |
  |---|---|---|---|---|---|---|---|---|
  | 탐지 | 2/50 | 6/30 | 16/30 | 22/30 | 20/20 | 3/50 | 20/20 | 20/20 (11-30) |

  11-30 Docker 재실행(S5-12 브랜치)에서는 1ms 4/50, 10ms 7/30, 25ms 16/30, 40ms 27/30, 100ms 20/20, `mtd_event` 1/50, `mtd_begin` 20/20, `mtd_check` 20/20(3회 반복 모두 20/20).

## 8. 11-11 결정 사항

> 11-11 `mtd.h` v1 확정. 아래 결정은 모두 확정 사항이다.

- [x] 검사 주기 T 기본값 → **50ms 확정** (`docs/poc/period-sweep.md`: max 지연 54ms로 100ms 목표에 2배 마진, CPU 0.12%/1000변수로 무시 가능. 제약은 CPU가 아니라 지연, T≤75ms면 지연 목표 충족)
- [x] 배열형 변수(지뢰 배치·칸 상태) 비교 방식 → **바이트 비교**. 해시도 전 바이트를 읽어야 해서 CPU 이득이 거의 없고, 칸 상태의 "열린 칸은 안 닫힘"(요소별 단방향) 규칙은 요소별 비교로만 검사 가능. 해시는 alert 표현용으로만. 오버헤드는 무시 가능(11-16 측정, `docs/poc/array-compare.md`).
- [x] `mtd_alloc` 필수 여부 → **선택**. 섀도만 쓰면 일반 변수도 `mtd_watch` 가능. `enable_mprotect=1`일 때만 보조 백엔드가 `mtd_alloc` 영역을 요구하고, 그 밖의 변수는 보조 백엔드가 건너뛴다(`docs/interface.md` §5와 일치).
- [x] 규칙 파일의 "변수-태그-사건" 매핑 표현 → **현행 변수 중심 유지**(변수마다 `behavior.allowed_in_tags`/`required_event`/`event_window_ms`). 검사 엔진의 변수 단위 검사와 1:1. `required_event` 의미론은 `docs/rules-format.md` 열린 질문으로 남김.
- [x] 콜백 재알림 억제(ack) → **라이브러리가 처리**. alert 직후 섀도 = 실제값(§4 의사코드). 변화 1건당 alert 1건이라 채점이 단순하고 알림 폭주가 없다.
- [x] 감시 대상 생애주기 → **주소 기반 `mtd_unwatch(addr)` + `mtd_free(p)` 추가**(§3). 근거: T1 게임(PR #10)은 판마다 `GameState`를 새로 할당·해제한다(봇 `--speed-ms 0`으로 10분 실행 ≈ 3,470만 판, 2026-11-11 측정). 해제 API가 없으면 ① 해제된 주소 검사(오탐·정의되지 않은 동작) ② 감시 테이블 무한 증가 ③ `mtd_alloc` 누수. 실제 프로그램도 객체를 재할당하므로 게임에서 주소를 고정하지 않고 **라이브러리가 대응**한다.
- [x] 주입기(T2)의 대상 주소 확보 → **게임이 주소를 통지**(메모리 스캔은 구현하지 않음). 게임은 `GameState` 수명 지점(생성 직후·지뢰 배치 직후·해제 직전)마다 같은 주소 정보를 **libmtd와 주입기 양쪽**에 넘긴다:
  - 생성 직후: `mine_field`를 뺀 감시 변수 6개(`safe_cells` 포함) `mtd_watch` → 주소 로그에 `state_alloc` 기록
  - 지뢰 배치 직후(첫 클릭): `mine_field` `mtd_watch` → 주소 로그에 `field_watch` 기록. 첫 클릭의 배치 변화가 불변 위반 오탐이 되지 않게 한다
  - 해제 직전: 주소 로그에 `state_free` 기록 → 감시 중인 변수마다 `mtd_unwatch` → 메모리 해제
  - 주소 로그 형식과 채점 규칙은 `docs/interface.md` §3.1·§4.
