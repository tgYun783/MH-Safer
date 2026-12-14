#!/usr/bin/env python3
"""2048 변조 시연 자동 녹화 (S7-01). record.sh가 컨테이너 안에서 부른다.

demo.sh로 만든 tmux 세션(왼쪽 2048 | 가운데 scanmem | 오른쪽 알림)에 가상 터미널로 붙어
출력을 asciicast v2(.cast)로 기록하고, 그동안 키 입력을 tmux send-keys로 대신 친다.
게임·scanmem·libmtd는 실제로 돈다. 사람 대신 스크립트가 입력할 뿐이다.

사용: python3 record_demo.py <출력.cast> <열> <행>
끝나면 결과 요약(검색 횟수, stack 번호, alert 줄)을 stdout에 JSON으로 낸다.
"""
import codecs
import json
import os
import pty
import re
import select
import subprocess
import sys
import threading
import time

OUT, COLS, ROWS = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
S = "demo"
ALERTS = "/tmp/mtd-alerts.log"
summary = {"searches": [], "stack_idx": None, "alerts": [], "ok": False}


def tmux(*args):
    return subprocess.run(["tmux", *args], capture_output=True, text=True).stdout


def pane(i):
    return tmux("capture-pane", "-p", "-t", f"{S}:0.{i}")


def score():
    m = re.search(r"(\d+) pts", pane(0))
    return int(m.group(1)) if m else None


def key(i, k, wait=0.0):
    tmux("send-keys", "-t", f"{S}:0.{i}", k)
    time.sleep(wait)


def type_text(i, text, per=0.12):
    for ch in text:
        tmux("send-keys", "-t", f"{S}:0.{i}", "-l", ch)
        time.sleep(per)
    key(i, "Enter", 1.2)


def play(n):
    moves = ["Left", "Down", "Right", "Down"]
    for j in range(n):
        key(0, moves[j % len(moves)], 0.45)
    time.sleep(0.6)


def matches():
    found = re.findall(r"we currently have (\d+) matches|match identified", pane(1))
    if not found:
        return None
    last = found[-1]
    return 1 if last == "" else int(last)


def driver(stop):
    time.sleep(3.0)                      # 첫 화면을 보여 준다
    play(6)                              # 정상 플레이: 알림 없음
    time.sleep(1.5)
    for _ in range(6):                   # 값 검색으로 score 주소 좁히기
        s = score()
        type_text(1, str(s))
        m = matches()
        summary["searches"].append({"score": s, "matches": m})
        if m is not None and m <= 2 and len(summary["searches"]) >= 2:
            break
        play(4)
    type_text(1, "list")
    time.sleep(1.0)
    rows = [l for l in pane(1).splitlines() if re.match(r"^\[\s*\d+\]", l)]
    stack = [l for l in rows if "stack" in l]
    if stack:
        idx = int(re.match(r"^\[\s*(\d+)\]", stack[-1]).group(1))
        summary["stack_idx"] = idx
        time.sleep(1.5)
        type_text(1, f"set {idx}=999999")
    time.sleep(2.5)                      # 알림이 뜨는 것을 보여 준다
    play(1)                              # 게임이 다시 그려져 바뀐 점수가 보인다
    time.sleep(3.5)
    with open(ALERTS, encoding="utf-8", errors="replace") as f:
        summary["alerts"] = [l.strip() for l in f if l.startswith("{")]
    summary["ok"] = bool(summary["alerts"])
    stop.set()


def main():
    pid, fd = pty.fork()
    if pid == 0:
        os.environ["TERM"] = "xterm-256color"
        os.execvp("tmux", ["tmux", "-u", "attach", "-t", S])
    import fcntl, struct, termios
    fcntl.ioctl(fd, termios.TIOCSWINSZ, struct.pack("HHHH", ROWS, COLS, 0, 0))
    stop = threading.Event()
    threading.Thread(target=driver, args=(stop,), daemon=True).start()
    t0 = time.time()
    dec = codecs.getincrementaldecoder("utf-8")("replace")  # 조각 경계에서 한글이 깨지지 않게
    with open(OUT, "w", encoding="utf-8") as cast:
        cast.write(json.dumps({"version": 2, "width": COLS, "height": ROWS,
                               "timestamp": int(t0), "env": {"TERM": "xterm-256color"}}) + "\n")
        while not stop.is_set():
            r, _, _ = select.select([fd], [], [], 0.1)
            if fd in r:
                try:
                    data = os.read(fd, 65536)
                except OSError:
                    break
                if not data:
                    break
                text = dec.decode(data)
                if text:
                    cast.write(json.dumps([round(time.time() - t0, 4), "o", text]) + "\n")
    tmux("kill-server")
    print(json.dumps(summary, ensure_ascii=False))


if __name__ == "__main__":
    main()
