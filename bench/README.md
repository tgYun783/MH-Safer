# bench (T5)

자원 측정(감시 대상 수별 CPU·RSS·지연). 검사 주기 스윕은 `docs/poc/period-sweep.md`, 배열 비교 비용은 `docs/poc/array-compare.md`.

| 프로그램 | 내용 | 결과 |
|---|---|---|
| `bench_resource` | 감시 변수 수별 CPU·RSS·대상 지연 (S5-13) | 아래 "자원 측정" |
| `bench_array_compare` | 배열 바이트 비교 오버헤드 (S2-14) | `docs/poc/array-compare.md` |

**그래프**: `bench/resource-graphs.svg`
**재생성**: `python3 scripts/plot_resource.py results/2026-11-30_resource/resource.csv bench/resource-graphs.svg`

## 자원 측정 (S5-13, 2026-11-30)

**목표** (`docs/plan.md` §1): 감시 변수 10개 기준 CPU +10% 이하, 메모리 +20MB 이하. 판정 기준은 `docs/sprints/sprint-5.md` PM 결정 8.

### 조건
| 항목 | 값 |
|---|---|
| 커밋 | `12357b0` (dirty 0) |
| 빌드 | Release, `mh-safer-dev`(g++ 13.3) |
| 환경 | Apple M2 8코어, macOS의 Docker Desktop 29.8.0 VM(Linux 7.0.12-linuxkit aarch64, nproc 8) — **가상화 환경 수치** |
| libmtd | `period_ms` 50, `enable_mprotect` 0 |
| 반복 | 구성마다 3회, 구성마다 새 프로세스. 다른 측정·실험과 동시에 돌리지 않음 |
| 원본 | `results/2026-11-30_resource/resource.csv`(합성), `results/2026-11-30_resource/game.csv`(게임) |

**합성 대상(`bench_resource`)**: 10ms마다 한 번 갱신하는 루프. 갱신 = `mtd_begin("tick")` → 감시 변수 N개(uint32)를 1씩 올림 → `mtd_end`. libmtd 끔(기준선)은 같은 갱신을 begin/end 없이 한다. 워밍업 1초 뒤 10초 구간을 잰다.
- CPU = 프로세스 CPU 시간(user+sys) / 벽시계(코어 1개 = 100%)
- RSS = 구간 끝 `VmRSS`
- 대상 지연 = 갱신 1회(begin~end 포함)에 걸린 시간

**실제 게임**: `minesweeper --bot --difficulty hard --speed-ms 50`을 60초 실행, 시드 1~3. 감시 변수는 7개(스칼라 5 + 배열 2)이고, 비교 대상은 `--no-mtd` 실행이다.
- CPU = 자식 rusage / 벽시계
- RSS = 실행 중 0.2초마다 읽은 `VmHWM`(최고 RSS)

### 결과: 감시 변수 수별 (합성, 3회 평균. 최대는 3회 중 최댓값)
| 감시 변수 | CPU 끔 → 켬 (%) | CPU 증가 (%p) | RSS 증가 | 갱신 p50 끔 → 켬 (µs) | 갱신 p99 끔 → 켬 (µs) | 갱신 최대 켬 (µs) | 정상 alert |
|---|---|---|---|---|---|---|---|
| 1 | 0.350 → 0.477 | +0.13 | +197KB | 0.38 → 3.32 | 1.51 → 21.22 | 204 | 0 |
| **10** | 0.334 → 0.490 | **+0.16** | **+208KB** | 0.46 → 3.96 | 1.67 → 55.38 | 1,443 | 0 |
| 100 | 0.345 → 0.514 | +0.17 | +212KB | 0.67 → 8.99 | 1.92 → 71.86 | 145 | 0 |
| 1000 | 0.355 → 1.139 | +0.78 | +372KB | 2.08 → 60.32 | 4.57 → 155.75 | 1,909 | 0 |

### 결과: 실제 게임 (감시 변수 7개, 시드 1~3)
| 시드 | CPU `--no-mtd` (%) | CPU libmtd (%) | 최고 RSS `--no-mtd` | 최고 RSS libmtd |
|---|---|---|---|---|
| 1 | 0.181 | 0.342 | 3,300KB | 3,532KB |
| 2 | 0.189 | 0.358 | 3,300KB | 3,532KB |
| 3 | 0.204 | 0.361 | 3,288KB | 3,512KB |
| 평균 | 0.191 | 0.354 (**+0.16%p**, 상대 +85%) | 3,296KB | 3,525KB (**+229KB**) |

### 판정 (10개 기준)
| 목표 | 결과 | 판정 |
|---|---|---|
| CPU +10% 이하 (코어 1개 기준 %p, PM 결정 8) | 합성 10개 +0.16%p, 게임 7개 +0.16%p | 달성 (목표의 1/60) |
| 메모리 +20MB 이하 | 합성 10개 +208KB, 게임 +229KB | 달성 (목표의 1/90) |

**상대 증가율 주의**: 게임 CPU는 0.19%에서 0.35%로 상대 +85%다. 기준선이 코어 1개의 0.2%뿐이라 조금만 늘어도 상대값이 커진다. 그래서 판정은 %p로 하고, 상대값은 함께 적는다(PM 결정 8).

### 해석
- **CPU**는 감시 변수 100개까지 +0.2%p 안팎으로 거의 평평하다. 1000개에서 +0.78%p다. 검사 스레드가 50ms마다 깨어나는 고정 비용이 대부분이고, 변수 수에 비례하는 비교 비용은 1000개에서야 보인다. `docs/poc/period-sweep.md`(1000개 검사 스레드 0.12%)와 같은 결론이다.
- **메모리**는 변수 수와 거의 무관하게 약 +0.2MB다(검사 스레드 스택·감시 테이블·섀도). 1000개도 +0.37MB다.
- **대상 지연**(게임 루프에 더해지는 시간)은 갱신 1회 p50 기준 10개 4µs, 1000개 60µs다. `mtd_begin`이 구간에 넣는 변수마다 섀도와 한 번 비교하고(S2-12), `mtd_end`가 규칙 검사·동기화를 하기 때문이다.
  - p99는 10개 55µs, 1000개 156µs다. 검사 스레드가 락을 잡고 비교하는 동안 begin/end가 기다리는 경우로 보이지만, 원인은 미측정이다.
  - 최대값 1~2ms는 3회 중 한 번씩 나온 튀는 값이다(VM 스케줄링 영향 가능, 미확인).
  - 게임 한 틱(`--speed-ms 50` = 50ms)에 비하면 p99도 0.3% 이하다.
- **실용 규모**: 1000개까지 CPU +1%p 미만, 메모리 +0.4MB 미만이라 자원은 제약이 아니다. 감시 규모를 제한하는 것은 갱신 지연(1000개 p99 0.16ms)과 탐지 지연(검사 주기 T, `docs/poc/period-sweep.md`)이다.

### 한계
- Docker Desktop VM 측정이다. 절대값은 실제 Linux 기기와 다를 수 있다.
- 합성 변수는 4바이트 스칼라다. 배열 비용은 `docs/poc/array-compare.md`(480바이트 1회 13.3ns)에 있다.
- 게임은 10개가 아니라 7개다. 10개 기준 판정은 합성 결과로 하고, 게임은 실제 사용 조건 확인용이다.
- `mtd_check` 호출 1회 비용은 미측정(S5-17, 선택)이다.

### 재현
```bash
scripts/dev.sh build    # Release 빌드
docker run --rm -v "$PWD":/work -w /work mh-safer-dev bash -c \
  'git config --global --add safe.directory /work; bench/run_resource.sh results/<날짜>_resource/resource.csv'
# 환경 변수: VARS("1 10 100 1000") REPS(3) SECONDS_PER(10) TICK_MS(10) PERIOD_MS(50) GAME_SECONDS(60, 0이면 게임 생략)
# 소요: 약 11분 (합성 24회 × 11초 + 게임 6회 × 60초)
```
