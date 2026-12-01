#!/usr/bin/env python3
"""Compare baseline and libmtd scores from experiment result directories."""
from __future__ import annotations

import json
import sys
from collections import defaultdict
from pathlib import Path
from typing import Any


def _load(path: Path) -> dict[str, Any]:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, json.JSONDecodeError) as exc:
        raise ValueError(f"cannot read {path}: {exc}") from exc
    if not isinstance(value, dict):
        raise ValueError(f"{path}: expected a JSON object")
    return value


def _rate(numerator: int, denominator: int) -> float | None:
    return numerator / denominator if denominator else None


def _count(record: dict[str, Any], key: str, where: str) -> int:
    if key not in record:
        raise ValueError(f"{where}.{key}: missing count")
    value = record[key]
    if isinstance(value, bool) or not isinstance(value, int) or value < 0:
        raise ValueError(f"{where}.{key}: expected a nonnegative integer")
    return value


def _percent(rate: float | None) -> str:
    return "—" if rate is None else f"{rate * 100:.2f}%"


def main(dirs: list[str]) -> int:
    if not dirs:
        print(f"usage: {Path(sys.argv[0]).name} results/<run> ...", file=sys.stderr)
        return 2
    totals: dict[str, dict[str, int]] = defaultdict(
        lambda: {
            "runs": 0,
            "scopes": 0,
            "baseline_tp": 0,
            "baseline_fn": 0,
            "baseline_hidden_labels": 0,
            "baseline_hidden_tp": 0,
            "baseline_fp": 0,
            "libmtd_tp": 0,
            "libmtd_fn": 0,
            "libmtd_hidden_labels": 0,
            "libmtd_hidden_tp": 0,
            "libmtd_fp": 0,
        }
    )
    try:
        for directory in sorted(Path(item) for item in dirs):
            meta = _load(directory / "meta.json")
            baseline = _load(directory / "baseline_score.json")
            libmtd = _load(directory / "score.json")
            stats = _load(directory / "stats.json")
            experiment = meta.get("experiment")
            if not isinstance(experiment, str) or not experiment:
                raise ValueError(f"{directory}/meta.json: missing experiment name")
            counts = baseline.get("counts", {})
            libmtd_counts = libmtd.get("counts", {})
            if not isinstance(counts, dict) or not isinstance(libmtd_counts, dict):
                raise ValueError(f"{directory}: score counts must be JSON objects")
            scopes = stats.get("mtd_end_count")
            if isinstance(scopes, bool) or not isinstance(scopes, int) or scopes < 0:
                raise ValueError(f"{directory}/stats.json: invalid mtd_end_count")
            row = totals[experiment]
            row["runs"] += 1
            row["scopes"] += scopes
            for key in ("tp", "fn", "hidden_labels", "hidden_tp", "fp"):
                row[f"baseline_{key}"] += _count(counts, key, str(directory / "baseline_score.json"))
                row[f"libmtd_{key}"] += _count(libmtd_counts, key, str(directory / "score.json"))
    except (ValueError, TypeError) as exc:
        print(f"baseline summary error: {exc}", file=sys.stderr)
        return 2

    print("| 실험 | 실행 수 | baseline 탐지율 | libmtd 탐지율 | 은닉형 탐지(baseline/libmtd) "
          "| baseline 오탐률 | libmtd 오탐률 |")
    print("|---|---:|---:|---:|---:|---:|---:|")
    for experiment, row in sorted(totals.items()):
        baseline_detection = _rate(
            row["baseline_tp"], row["baseline_tp"] + row["baseline_fn"]
        )
        libmtd_detection = _rate(row["libmtd_tp"], row["libmtd_tp"] + row["libmtd_fn"])
        baseline_hidden = (
            f"{row['baseline_hidden_tp']}/{row['baseline_hidden_labels']}"
            if row["baseline_hidden_labels"] else "—"
        )
        libmtd_hidden = (
            f"{row['libmtd_hidden_tp']}/{row['libmtd_hidden_labels']}"
            if row["libmtd_hidden_labels"] else "—"
        )
        baseline_fp = _rate(row["baseline_fp"], row["scopes"])
        libmtd_fp = _rate(row["libmtd_fp"], row["scopes"])
        print(f"| {experiment} | {row['runs']} | {_percent(baseline_detection)} "
              f"| {_percent(libmtd_detection)} | {baseline_hidden} vs {libmtd_hidden} "
              f"| {_percent(baseline_fp)} | {_percent(libmtd_fp)} |")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
