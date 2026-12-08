#!/usr/bin/env python3
"""S5-13 자원 측정 CSV에서 CPU/RSS/갱신 지연 SVG 그래프를 만든다."""

import csv
import sys
from collections import defaultdict
from pathlib import Path
from statistics import mean


def load(path: Path) -> dict:
    rows = defaultdict(list)
    with path.open(encoding="utf-8") as f:
        lines = (line for line in f if not line.startswith("#"))
        for row in csv.DictReader(lines):
            key = (int(row["vars"]), int(row["mtd"]))
            for name in ("cpu_pct", "rss_kb", "hwm_kb", "tick_us_p50", "tick_us_p99"):
                rows[(key, name)].append(float(row[name]))
    return rows


def averaged(rows: dict) -> dict:
    result = {}
    names = ("cpu_pct", "rss_kb", "hwm_kb", "tick_us_p50", "tick_us_p99")
    for vars_ in (1, 10, 100, 1000):
        for mtd in (0, 1):
            for name in names:
                result[(vars_, mtd, name)] = mean(rows[((vars_, mtd), name)])
    return result


def esc(text: str) -> str:
    return text.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def panel(x: int, y: int, w: int, h: int, title: str, ylabel: str,
          off: list[float], on: list[float], max_y: float) -> str:
    pad_l, pad_r, pad_t, pad_b = 70, 25, 45, 55
    pw, ph = w - pad_l - pad_r, h - pad_t - pad_b
    vars_ = [1, 10, 100, 1000]
    out = [f'<text x="{x + w // 2}" y="{y + 24}" text-anchor="middle" '
           f'font-size="16" font-weight="bold">{esc(title)}</text>',
           f'<text x="{x + 15}" y="{y + h // 2}" text-anchor="middle" '
           f'transform="rotate(-90 {x + 15} {y + h // 2})" font-size="12">{esc(ylabel)}</text>']
    for i in range(6):
        gy = y + pad_t + ph * i / 5
        label = max_y * (5 - i) / 5
        out.append(f'<line x1="{x + pad_l}" y1="{gy:.1f}" x2="{x + w - pad_r}" y2="{gy:.1f}" '
                   'stroke="#ddd" stroke-width="1"/>')
        out.append(f'<text x="{x + pad_l - 8}" y="{gy + 4:.1f}" text-anchor="end" '
                   f'font-size="11">{label:.2g}</text>')
    for i, v in enumerate(vars_):
        gx = x + pad_l + pw * i / 3
        out.append(f'<line x1="{gx:.1f}" y1="{y + pad_t}" x2="{gx:.1f}" '
                   f'y2="{y + h - pad_b}" stroke="#eee" stroke-width="1"/>')
        out.append(f'<text x="{gx:.1f}" y="{y + h - 20}" text-anchor="middle" '
                   f'font-size="11">{v}</text>')
    for i, series in enumerate((off, on)):
        points = []
        for j, v in enumerate(vars_):
            yv = y + pad_t + ph * (1 - series[j] / max_y)
            gx = x + pad_l + pw * j / 3
            points.append(f"{gx:.1f},{yv:.1f}")
        color = "#777" if i == 0 else "#2563eb"
        label = "libmtd 끔" if i == 0 else "libmtd 켬"
        out.append(f'<polyline points="{" ".join(points)}" fill="none" stroke="{color}" '
                   'stroke-width="2.5"/>')
        for point in points:
            gx, gy = point.split(",")
            out.append(f'<circle cx="{gx}" cy="{gy}" r="3.5" fill="{color}"/>')
        lx = x + w - pad_r - (80 if i == 0 else 155)
        out.append(f'<line x1="{lx}" y1="{y + 10}" x2="{lx + 18}" y2="{y + 10}" '
                   f'stroke="{color}" stroke-width="2.5"/>')
        out.append(f'<text x="{lx + 24}" y="{y + 14}" font-size="11">{label}</text>')
    out.append(f'<text x="{x + w // 2}" y="{y + h - 3}" text-anchor="middle" '
               'font-size="12">감시 변수 수</text>')
    return "\n".join(out)


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: plot_resource.py resource.csv output.svg", file=sys.stderr)
        return 2
    csv_path, output = Path(sys.argv[1]), Path(sys.argv[2])
    result = averaged(load(csv_path))
    vars_ = [1, 10, 100, 1000]

    cpu_off = [result[(v, 0, "cpu_pct")] for v in vars_]
    cpu_on = [result[(v, 1, "cpu_pct")] for v in vars_]
    rss_off = [result[(v, 0, "rss_kb")] / 1024 for v in vars_]
    rss_on = [result[(v, 1, "rss_kb")] / 1024 for v in vars_]
    p50_on = [result[(v, 1, "tick_us_p50")] for v in vars_]
    p50_off = [result[(v, 0, "tick_us_p50")] for v in vars_]

    svg = ['<svg xmlns="http://www.w3.org/2000/svg" width="1320" height="420" '
           'viewBox="0 0 1320 420">',
           '<rect width="1320" height="420" fill="white"/>']
    svg.append(panel(10, 10, 430, 400, "CPU 사용량", "CPU (%)",
                     cpu_off, cpu_on, 1.4))
    svg.append(panel(440, 10, 430, 400, "RSS", "RSS (MiB)",
                     rss_off, rss_on, 4.0))
    svg.append(panel(870, 10, 430, 400, "갱신 지연 p50", "지연 (µs)",
                     p50_off, p50_on, 70))
    svg.append('</svg>')
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text("\n".join(svg), encoding="utf-8")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
