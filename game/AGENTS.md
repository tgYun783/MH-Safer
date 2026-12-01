# game/AGENTS.md — T1 지뢰찾기 + 자동 플레이 봇

루트 `AGENTS.md`를 먼저 읽는다. 이 문서는 `game/`에서만 필요한 맥락과 주의점이다.

## 이 모듈이 하는 일
libmtd의 첫 사용처이자 실험 대상 프로그램. 시드 기반 터미널 지뢰찾기와 화면 없는 봇(`--bot`, 안전 칸만 무작위로 연다).
담당: 전유정. libmtd 연결(통합, S2-06)은 PM.

## 파일
- `minesweeper.hpp/.cpp` — 게임 규칙과 `GameState`(감시 대상 변수가 모인 구조체)
- `main.cpp` — 대화형·봇 실행, 명령줄 옵션(`--rules`·`--no-mtd`·`--alert-log`·`--stats`·`--scope-hold-ms` 포함)
- `scope_hold.hpp/.cpp` — 실험용 구간 유지 옵저버(S5-19)
- `mtd_glue.hpp/.cpp` — libmtd 연결(`MtdMonitor`, S3-02). `StateObserver` 훅 → `mtd_watch`/`mtd_unwatch`/`mtd_begin`/`mtd_end`/`mtd_event`, alert JSONL
- `baseline_monitor.hpp/.cpp` — S5-25의 문맥·규칙 없는 50ms 값 변경 기준선과 JSONL
- `rules.json` — 이 게임의 변수 규칙(libmtd 규칙 파일). 형식은 `docs/rules-format.md`
- `tests/` — doctest

## 게임 변수와 감시 메타데이터
`timer`, `mines_remaining`, `mine_field`, `cell_state`, `cells_opened`, `game_state`.
이름은 `rules.json`·`mtd_watch`·주소 로그·정답 라벨에서 **같은 키**다. 바꾸면 네 곳을 같이 바꾼다.
`safe_cells`는 `game_state` 승리 정당성을 검사하기 위한 불변 메타데이터 변수다. 규칙 파일에 선언하고 감시하지만, 여섯 핵심 게임 변수와 구분한다.

## 꼭 지킬 것
- **값 변경은 구간 안에서만**: 감시 변수를 바꾸는 코드는 해당 구간(`tick`·`flag`·`reveal`·`win-check`) 안에 있어야 한다. 구간 밖 대입은 곧 오탐이다. 칸 열기(`reveal`)와 승패 대입(`win-check`)은 다른 구간(11-11 결정). 코어는 `Game::scope_begin`/`scope_end`(옵저버 훅)로 감싼다. `test_game`의 "봇 1,000판" 테스트가 구간 밖 변화 0과 구간별 허용 변수를 검사하므로, 감시 변수를 바꾸는 코드를 추가하면 이 테스트가 잡는다.
- **판 교체 경로와 순서**: 판 교체는 `replace_game()` 한 경로로만 한다. 새 `Game`을 만들기 전에 이전 판을 먼저 해제한다(`game.reset()`). 순서가 바뀌면 감시 수가 순간적으로 11개가 되고 주소 로그에서 판이 겹친다.
- 봇이 안전한 칸을 열 수 없고 `playing` 상태가 1초 이상 지속되면 판을 버리고 새 판으로 교체한다. 버린 판은 `abandoned_games`로 따로 집계한다.
- **수명 순서**(`docs/interface.md` §3.1): 생성 직후 `mine_field`를 뺀 6개 `mtd_watch` → `state_alloc` 기록 / 지뢰 배치 직후 `mine_field` `mtd_watch` → `field_watch` 기록 / `state_free` 기록 → `mtd_unwatch` → 해제. 순서를 바꾸면 주입기·채점이 틀어진다.
- **실험 옵션 `--scope-hold-ms N --scope-file F`**(S5-19, 구간 안 변조 실험 전용): `ScopeHold`(`scope_hold.hpp`)가 옵저버 맨 바깥에서 모든 구간 끝에 N ms 기다린 뒤 `mtd_end`로 넘긴다. 기다리는 동안 구간 표시 변수에 태그 코드(tick 1, flag 2, reveal 3, win-check 4)를 두고, 그 주소를 F(JSON)에 쓴다. 표시 변수는 감시하지 않고 주소 로그에도 없다. 기본 0이면 옵저버를 끼우지 않아 정상·T·V·H 실행은 바뀌지 않는다.
- **게임 지식은 여기에**: 변수 규칙을 libmtd 코드로 옮기지 않는다. `rules.json`을 고친다.
- 오탐률 측정용 봇 실행은 `--speed-ms`를 줘서 한 판이 수 초 이상 이어지게 한다(`--speed-ms 0`이면 `timer`가 한 번도 오르지 않음). 측정 조건은 `docs/experiment.md`(S2-05).

## 확인 방법
```bash
scripts/dev.sh build    # test_game(구간 규칙), test_game_mtd(실제 libmtd: 정상 alert 0·감시 수·변조 탐지)
./build/game/minesweeper --bot --difficulty hard --seed 1 --speed-ms 50 --duration-sec 600 \
  --alert-log alerts.jsonl --stats stats.json
```
