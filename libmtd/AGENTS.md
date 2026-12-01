# libmtd/AGENTS.md — 감시 라이브러리

루트 `AGENTS.md`를 먼저 읽는다. 이 문서는 `libmtd/`에서만 필요한 맥락과 주의점이다.

## 이 모듈이 하는 일
게임 등 사용 프로그램에 링크되는 메모리 변조 탐지 라이브러리. 탐지 2지점:
- **검사 스레드(주기 T, 기본 50ms)**: 구간 밖에서 실제값 ≠ 섀도 → behavior alert (행위 기반)
- **`mtd_end`(동기)**: 구간 안 변화가 규칙에 맞는지 → prediction alert (예측 기반)

설계 근거는 `docs/monitoring-design.md`, 데이터 형식은 `docs/interface.md`, 규칙 파일은 `docs/rules-format.md`.

## 담당
| 계층 | 내용 | 담당 |
|---|---|---|
| L1·L2 | 공개 API, 감시 테이블, 검사 스레드, `mtd_alloc`/`mtd_free` | PM (11-30 우진에게서 넘겨받음) |
| L3 | 행위 탐지: 구간·사건·ack·해제 직전 마지막 검사·`mtd_check` | PM (11-30 우진에게서 넘겨받음) |
| L4·L5 | 예측 규칙 검사, 규칙 파서, 판정 결합 | 전유정 |

모듈 경계를 넘는 내부 인터페이스(규칙 조회·예측 검사 호출 지점)는 `src/` 내부 헤더로 정하고, 바꿀 때는 두 담당자가 함께 승인한다(S2-13).

## 파일
- `include/mtd.h` — 공개 C API. **v1 기준 문서는 이 헤더**다(설계 문서와 다르면 헤더가 맞다).
- `include/mtd.hpp` — C++ RAII 래퍼(`mtd::Session`, `mtd::Scope`). 헤더 안에서만 C++ 사용.
- `src/` — 구현. 플랫폼 의존 코드(mmap, mprotect)는 별도 파일로 격리해 섀도 엔진은 OS 중립으로 둔다.
- `tests/` — doctest 단위 테스트. 테스트 하나 = 실행 파일 하나 + `add_test`.

## 꼭 지킬 것
- **API 경계**: `extern "C"` 함수 밖으로 C++ 예외가 나가지 않게 모든 진입점에서 잡아 `MTD_ERR`로 바꾼다. nlohmann/json 파싱 예외도 마찬가지. STL 타입을 공개 헤더(`mtd.h`)에 넣지 않는다.
- **게임 지식 금지**: 변수 이름·태그(`tick`, `reveal` 등)를 코드에 하드코딩하지 않는다. 전부 `rules.json`에서 온다. 테스트에서만 예시 이름 사용.
- **감시 수명**: `mtd_unwatch(addr)` 반환 뒤에는 검사 스레드가 그 주소를 절대 읽지 않는다(락으로 보장). 사용 프로그램은 판마다 상태를 재할당한다(10분에 수천만 회) → 등록·해제 경로는 누수·증가 없이 가볍게.
- **해제 직전 마지막 검사**(S5-18): `mtd_unwatch`·`mtd_free`는 지우기 전에 구간 밖 변화를 한 번 본다(`check_now`). 그래서 사용 프로그램은 **메모리를 해제하기 전에** `mtd_unwatch`를 불러야 한다(해제 뒤 부르면 해제된 메모리를 읽는다 — 원래도 금지).
- **판단 지점 검사**(S5-12): `mtd_check(addr)`도 같은 `check_now`를 쓴다(락 + 변수 1개 비교). 열린 구간 안이면 검사하지 않고 `MTD_OK`. 일시 변조 대응용이라 게임이 값을 읽어 판단하는 자리에서만 부른다(매 프레임 전체 변수에 부르면 주기 검사를 대신하게 되니 하지 않는다).
- **콜백**: `on_alert`는 검사 스레드 문맥에서 호출된다. 콜백 호출 중 엔진 락을 잡고 있으면 콜백이 API를 다시 부를 때 교착된다 — 락 밖에서 호출한다.
- **시그널 핸들러**(mprotect 보조 백엔드): async-signal-safe 코드만. 할당·예외·락·`std::` 컨테이너 금지, 미리 할당한 고정 버퍼에만 기록.
- **수치**: 성능·지연 수치는 측정한 것만 문서에 쓴다. 측정 안 했으면 "미측정".

## 확인 방법
```bash
scripts/dev.sh build                                   # Docker 빌드 + 전체 ctest
ctest --test-dir build -R <테스트이름> --output-on-failure
```
스레드·수명 관련 변경은 ASan/TSan 빌드로도 돌려 본다(`-DCMAKE_CXX_FLAGS=-fsanitize=address` 등).
- **TSan 알려진 보고**: `test_engine`·`test_behavior`에서 각 3건의 data race가 나온다(11-30, `main`과 S5-18 브랜치 동일). 검사 스레드가 감시 메모리를 `memcpy`로 읽는 동안 테스트 스레드가 락 없이 같은 변수를 쓰는 것(외부 변조 흉내)이다. 라이브러리는 사용 프로그램의 메모리를 락 없이 읽는 설계라 사라지지 않는다. 이 3건 외의 새 보고가 나오면 조사한다. ASan은 보고 0건.

## 인수인계 (S5-11, 12-01 PM 정리)
우진(11-30 이탈)에게 질문을 보내지 않고, PM이 코드·테스트·1차 채점 결과로 정리했다(`docs/sprints/sprint-5.md` 진행 기록 11-30). 이 절을 최신으로 유지한다. 열린 일은 GitHub Issues에.

### 처음 읽는 순서 (`src/mtd.cpp`, 667행)
1. 파일 머리 주석 — 감시 모델·메모리 안전·경계 규칙 요약
2. `Var`·`Window`·`PendingAlert` (47~70행 부근) — 감시 테이블 항목, 열린 구간, 전달 대기 alert
3. `Engine::run`·`scan`·`deliver` — 검사 스레드. 주기 T마다 `scan`(구간 밖 변수만 `detect_outside`), 큐에 쌓인 alert는 **락을 풀고** 콜백으로 전달
4. `detect_outside`·`check_now` — 행위 판정 한 곳. 주기 검사·`mtd_begin` 직전 비교(S2-12)·해제 직전 검사(S5-18)·`mtd_check`(S5-12)가 모두 이 함수를 거친다. 바뀌면 alert를 큐에 넣고 섀도를 실제값으로 맞춘다(ack)
5. `begin`·`end`·`close_window` — 구간. `mtd_end`에서 `required_event` 게이트 → 예측 검사(`prediction.hpp`의 `PredictFn`, 전유정) → 일관성 검사(`check_consistency`) → 섀도 동기화
6. `watch`·`unwatch`·`alloc`·`release` — 감시 수명
7. 파일 끝 `extern "C"` 래퍼 — 진입점마다 `try/catch(...)`

그 밖의 파일: `platform.hpp`·`platform_posix.cpp`(시각·페이지 할당만 OS 의존), `rules.hpp`·`rules_parser.cpp`·`prediction.*`(L4·L5, 전유정), `engine_test.hpp`(테스트 전용 훅: 규칙 직접 주입·예측 함수 바꾸기).

### 락과 스레드
- 엔진 상태는 전부 `mu_` 하나로 지킨다. 검사 스레드는 `scan` 동안 락을 잡고 감시 메모리를 `memcpy`로 읽는다.
- alert는 어디서 나든(검사 스레드·`mtd_begin`·`mtd_end`·`mtd_unwatch`·`mtd_free`·`mtd_check`) 큐에 넣고 `cv_`로 검사 스레드를 깨워 **검사 스레드가 락 밖에서** 콜백한다. 그래서 콜백은 항상 검사 스레드 문맥이고, API 호출 스레드에서 콜백이 불리지 않는다.
- `mtd_shutdown`은 스레드를 join한 뒤 정리한다. 남은 큐는 종료 직전에 전달한다. 콜백 안에서 `mtd_shutdown`을 부르면 교착 대신 detach로 빠져나가지만 문서상 금지다.

### 알려진 한계 (발표·보고서에 쓸 것)
| 한계 | 근거 | 상태 |
|---|---|---|
| 구간이 **열려 있는 동안** 끼어든 쓰기는 `mtd_end`가 합법으로 받아들일 수 있다(예측 규칙만 2차 방어) | `docs/monitoring-design.md` §7 | 미측정. 1차 채점의 H는 구간이 닫힌 뒤 0.5ms에 써서 behavior가 다 잡았다(`docs/results/2026-11-30_tamper.md` §3) |
| 구간 밖 변조는 behavior가 먼저 잡고 ack하므로 prediction alert가 나지 않는다 | 1차 채점 prediction 0건 | 구조. S5-23 범위 재결정(PM 결정 7) |
| 일시 변조(검사 사이 바꿨다 되돌림)는 주기 검사가 못 본다 | `tests/test_limits.cpp` | `mtd_check`(S5-12)로 판단 지점에서 보완. 게임 적용은 S5-05(선택) |
| 같은 이름 변수가 동시에 여러 개 감시되면 일관성 검사가 엉뚱한 인스턴스를 읽을 수 있다(`find_var`) | `mtd.cpp` `find_var` 주석 | 지뢰찾기·2048은 판이 하나라 해당 없음 |
| mprotect 보조 백엔드 미구현: `enable_mprotect=1`이면 `mtd_init`이 `MTD_ERR` | `Engine::init` | **발표에서 "미구현"으로 적는다**(12-01 PM). 내부 쓰기 보조라 외부 변조 탐지와 무관(`docs/poc/write-paths.md`) |
| `ptrace`로 대상을 멈추면 검사 스레드도 멈춘다 → 재개 후 다음 주기에 탐지 | §7 | 주입기는 `/proc/<pid>/mem` + 짧은 SIGSTOP |
| `mtd_shutdown`은 해제 직전 검사를 하지 않는다 | S5-18 | 종료 경로라 의도 |

### 자주 나는 문제와 대처
- **해제 뒤 `mtd_unwatch`**: 해제 직전 검사(S5-18)가 해제된 메모리를 읽는다. 순서는 항상 `state_free` 기록 → `mtd_unwatch` → 해제(`game/AGENTS.md` 수명 순서).
- **콜백에서 mtd_* 호출**: 콜백은 락 밖에서 불리지만 문서상 금지. 무거운 일·API 호출은 큐에 넘겨 다른 스레드에서.
- **타이밍 테스트 플레이키**: 주기 검사가 끼어들면 결과가 흔들린다. 즉시 검사 경로(`unwatch`·`mtd_check`)를 시험할 때는 `Fixture f(1000)`처럼 주기를 길게 잡는다. 주기 검사와 경쟁하는 값(예: `MTD_CHANGED` 횟수)은 단언하지 말고 출력만(S5-12에서 20회 중 19회 사례).
- **일관성 alert 이름**: 일관성 규칙 위반 alert의 `name`은 `when` 변수다(S3-23, 8576547). 채점기 라벨과 이름이 어긋나면 이것부터 본다.
- **Docker 빌드 경로**: `build/`는 `/work`에 마운트해 만든 캐시다. 다른 경로(`/src`)로 마운트하면 CMake 캐시 오류 → `-v "$PWD":/work -w /work`.
- **TSan 3건**: 아래 "확인 방법" 참고. 새 보고만 조사한다.

### 열린 이슈 (12-01)
- 감시 엔진(libmtd L1~L3) 관련 열린 이슈: **없음**. 생기면 담당 PM으로 단다.
- 관련 있는 열린 이슈: #44(게임 판 교체 경로 테스트, 전유정, S5-22), #33(게임 주소 로그 순서 회귀 테스트, 담당 없음 → #44가 끝나면 함께 닫을지 PM이 확인).
