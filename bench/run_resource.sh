#!/usr/bin/env bash
# run_resource.sh — S5-13(T5) 자원 측정 수집. Linux(또는 scripts/dev.sh 컨테이너) 안에서 실행.
#   감시 변수 수 VARS × {libmtd 끔, 켬} × 반복 REPS를 차례로 돌려 CSV 한 파일로 모은다.
#   실험(run-experiment.sh)과 동시에 돌리지 않는다(docs/experiment.md §2, CPU 경합).
#
# 사용: bench/run_resource.sh [출력 CSV]   (기본 results/<날짜>_resource/resource.csv)
# 환경 변수: BUILD(build) VARS("1 10 100 1000") REPS(3) SECONDS_PER(10) TICK_MS(10) PERIOD_MS(50)
#           GAME_SECONDS(60, 0이면 게임 측정 생략)
set -euo pipefail
cd "$(dirname "$0")/.."

BUILD=${BUILD:-build}
VARS=${VARS:-"1 10 100 1000"}
REPS=${REPS:-3}
SECONDS_PER=${SECONDS_PER:-10}
TICK_MS=${TICK_MS:-10}
PERIOD_MS=${PERIOD_MS:-50}
GAME_SECONDS=${GAME_SECONDS:-60}
OUT=${1:-results/$(date +%F)_resource/resource.csv}
mkdir -p "$(dirname "$OUT")"
BIN="$BUILD/bench/bench_resource"
GAME="$BUILD/game/minesweeper"
[[ -x $BIN ]] || { echo "없음: $BIN (먼저 빌드)" >&2; exit 1; }

{
  echo "# commit=$(git rev-parse --short HEAD 2>/dev/null || echo ?) dirty=$([[ -n $(git status --porcelain -- libmtd bench game 2>/dev/null) ]] && echo 1 || echo 0)"
  echo "# host=$(uname -srm) nproc=$(nproc) date=$(date -u +%FT%TZ)"
  echo "# reps=$REPS seconds=$SECONDS_PER tick_ms=$TICK_MS period_ms=$PERIOD_MS"
  echo -n "rep,"; "$BIN" --header
} > "$OUT"

for rep in $(seq 1 "$REPS"); do
  for n in $VARS; do
    for m in 0 1; do
      echo "rep $rep vars $n mtd $m" >&2
      echo -n "$rep," >> "$OUT"
      "$BIN" --vars "$n" --mtd "$m" --seconds "$SECONDS_PER" --tick-ms "$TICK_MS" --period-ms "$PERIOD_MS" >> "$OUT"
    done
  done
done
echo "→ $OUT" >&2

# 실제 게임(감시 변수 7개: 스칼라 5 + 배열 2) 봇 실행: --no-mtd 대 libmtd.
# CPU는 자식 rusage(wait4). RSS는 실행 중 /proc/<pid>/status의 VmHWM(최고 RSS)을 0.2초마다 읽은 마지막 값.
# (wait4의 ru_maxrss는 fork 직후 파이썬 메모리까지 들어가서 쓰지 않는다)
if [[ $GAME_SECONDS -gt 0 && -x $GAME ]]; then
  GOUT="$(dirname "$OUT")/game.csv"
  python3 - "$GAME" "$GAME_SECONDS" "$REPS" "$GOUT" <<'PY'
import os, subprocess, sys, time
game, secs, reps, out = sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4]
with open(out, "w") as f:
    f.write("rep,mtd,seconds,wall_s,cpu_pct,hwm_kb\n")
    for rep in range(1, reps + 1):
        for mtd in (0, 1):
            cmd = [game, "--bot", "--difficulty", "hard", "--seed", str(rep), "--speed-ms", "50",
                   "--duration-sec", str(secs), "--rules", "game/rules.json"]
            if not mtd:
                cmd.append("--no-mtd")
            print(f"game rep {rep} mtd {mtd}", file=sys.stderr)
            t0 = time.monotonic()
            p = subprocess.Popen(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            hwm = -1
            while True:
                pid, status, ru = os.wait4(p.pid, os.WNOHANG)
                if pid:
                    break
                try:
                    with open(f"/proc/{p.pid}/status") as st:
                        for line in st:
                            if line.startswith("VmHWM:"):
                                hwm = int(line.split()[1])
                except OSError:
                    pass
                time.sleep(0.2)
            p.returncode = status
            wall = time.monotonic() - t0
            if status != 0:
                sys.exit(f"game exited {status}: {cmd}")
            cpu = 100.0 * (ru.ru_utime + ru.ru_stime) / wall
            f.write(f"{rep},{mtd},{secs},{wall:.2f},{cpu:.3f},{hwm}\n")
print(f"→ {out}", file=sys.stderr)
PY
fi
