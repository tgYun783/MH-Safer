#!/usr/bin/env python3
"""2048 시연(S7-01) 알림 창: libmtd가 stderr로 내는 alert JSONL(docs/interface.md §2)을 크게 보여 준다.

사용: python3 alert_view.py <stderr 파일>
JSON이 아닌 줄(board 규칙 없음 경고 등)은 건너뛴다.
"""
import json
import os
import sys
import time

RED, BOLD, DIM, RESET = "\033[41;97m", "\033[1m", "\033[2m", "\033[0m"


def fmt(v) -> str:
    """섀도/실제값(16진 문자열)을 10진으로도 보여 준다."""
    try:
        return f"{int(str(v), 0)} ({v})"
    except ValueError:
        return str(v)


def main(path: str) -> None:
    while not os.path.exists(path):
        time.sleep(0.1)
    print(f"{BOLD}libmtd alerts{RESET}  {DIM}(watching: score){RESET}\n")
    print(f"{DIM}waiting... (normal play raises nothing){RESET}\n", flush=True)
    count = 0
    with open(path, encoding="utf-8", errors="replace") as f:
        while True:
            line = f.readline()
            if not line:
                time.sleep(0.05)
                continue
            try:
                a = json.loads(line)
            except json.JSONDecodeError:
                continue
            count += 1
            now = time.strftime("%H:%M:%S")
            change = ""
            if a.get("expected") is not None and a.get("actual") is not None:
                change = f"{fmt(a['expected'])} -> {fmt(a['actual'])}"
            print(f"{RED}{BOLD} ALERT #{count} {RESET} {now}")
            print(f"  var    {BOLD}{a.get('name')}{RESET}")
            print(f"  kind   {a.get('kind')} ({a.get('rule')})")
            if change:
                print(f"  value  {BOLD}{change}{RESET}")
            print(flush=True)


if __name__ == "__main__":
    main(sys.argv[1])
