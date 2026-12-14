#!/usr/bin/env bash
# 2048 변조 시연 (S7-01): scanmem으로 score를 값 검색해 바꾸면 libmtd alert가 뜬다.
# 화면 3분할(tmux): 왼쪽 2048 | 가운데 scanmem | 오른쪽 알림
#
#   examples/2048/demo.sh          # 호스트(macOS 등)에서 실행 → Docker 안에서 시연 화면을 띄운다
#
# 녹화 순서는 examples/2048/DEMO.md.
set -euo pipefail
cd "$(dirname "$0")/../.."

# ── 호스트: 이미지 준비 후 컨테이너 안에서 이 스크립트를 다시 실행 ──
if [ ! -f /.dockerenv ]; then
  docker build -q -t mh-safer-dev -f docker/Dockerfile . >/dev/null
  docker build -q -t mh-safer-demo -f examples/2048/demo.Dockerfile examples/2048 >/dev/null
  exec docker run --rm -it \
    --cap-add=SYS_PTRACE --security-opt seccomp=unconfined \
    -v "$PWD":/work -w /work mh-safer-demo bash examples/2048/demo.sh
fi

# ── 컨테이너: 빌드 ──
echo "2048 빌드 중..."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build -j --target game2048 >/dev/null
GAME=/work/build/examples/2048
ALERTS=/tmp/mtd-alerts.log
: >"$ALERTS"

# ── tmux 3분할 ──
S=demo
tmux -u new-session -d -s "$S" -x "${DEMO_COLS:-240}" -y "${DEMO_ROWS:-50}" \
  "MTD_RULES=/work/examples/2048/rules.json exec $GAME 2>$ALERTS"
tmux set -t "$S" -g mouse on
tmux set -t "$S" -g pane-border-status top
tmux set -t "$S" -g pane-border-format " #{pane_title} "
tmux set -t "$S" -g status off
tmux select-pane -t "$S:0.0" -T "2048 + libmtd (+13 lines)"

# 가운데: 게임 pid를 찾아 scanmem 연결 (주소를 모르는 상태에서 값으로 검색)
tmux split-window -h -t "$S:0.0" "bash -c '
  sleep 1; PID=\$(pgrep -x 2048 | head -1)
  printf \"\\033[1mAttacker: scanmem\\033[0m  (attached to 2048, pid \$PID)\\n\"
  printf \"  1) play a few moves on the left\\n\"
  printf \"  2) type the current score here; repeat until 2 matches\\n\"
  printf \"  3) list, then set N=999999  (N = the stack match)\\n\"
  printf \"     (the heap match is the libmtd shadow copy)\\n\\n\"
  exec scanmem -p \$PID'"
tmux select-pane -t "$S:0.1" -T "external tamper tool (scanmem)"

# 오른쪽: alert 표시
tmux split-window -h -t "$S:0.1" "exec python3 /work/examples/2048/alert_view.py $ALERTS"
tmux select-pane -t "$S:0.2" -T "libmtd alerts"

tmux select-layout -t "$S" even-horizontal
tmux select-pane -t "$S:0.0"
# DEMO_DETACHED=1: 세션만 만들고 붙지 않는다(record.sh 자동 녹화용)
[ "${DEMO_DETACHED:-0}" = 1 ] && exit 0
exec tmux -u attach -t "$S"
