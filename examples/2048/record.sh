#!/usr/bin/env bash
# 2048 변조 시연 자동 녹화 (S7-01): demo.sh 화면을 사람 대신 스크립트가 조작하며 녹화해 MP4로 만든다.
#
#   examples/2048/record.sh [출력 폴더=examples/2048/video]
#
# 결과: demo.cast(asciinema 원본), demo.gif, demo.mp4, summary.json(검색 과정·alert)
set -euo pipefail
cd "$(dirname "$0")/../.."
OUTDIR="${1:-examples/2048/video}"
COLS=210 ROWS=40

if [ ! -f /.dockerenv ]; then
  docker build -q -t mh-safer-dev -f docker/Dockerfile . >/dev/null
  docker build -q -t mh-safer-demo -f examples/2048/demo.Dockerfile examples/2048 >/dev/null
  docker build -q -t mh-safer-record -f examples/2048/record.Dockerfile examples/2048 >/dev/null
  exec docker run --rm -t \
    --cap-add=SYS_PTRACE --security-opt seccomp=unconfined \
    -v "$PWD":/work -w /work mh-safer-record bash examples/2048/record.sh "$OUTDIR"
fi

mkdir -p "$OUTDIR"
DEMO_DETACHED=1 DEMO_COLS=$COLS DEMO_ROWS=$((ROWS - 1)) bash examples/2048/demo.sh
python3 examples/2048/record_demo.py "$OUTDIR/demo.cast" $COLS $ROWS | tee "$OUTDIR/summary.json"

echo "GIF 변환..."
agg --font-family "DejaVu Sans Mono,Noto Sans Mono CJK KR" --font-size 20 \
    --theme monokai --idle-time-limit 3 "$OUTDIR/demo.cast" "$OUTDIR/demo.gif"
echo "MP4 변환..."
ffmpeg -loglevel error -y -i "$OUTDIR/demo.gif" -movflags faststart -pix_fmt yuv420p \
    -vf "scale=trunc(iw/2)*2:trunc(ih/2)*2" -r 30 "$OUTDIR/demo.mp4"
ls -la "$OUTDIR"
