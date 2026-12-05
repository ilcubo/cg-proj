#!/usr/bin/env python3
"""Energy lost up to maximum compression in an impact (jelly-wall/-collide).

For a body that starts with only kinetic energy (no gravity), the impact
begins when kinetic energy first falls below 99 % of its start value, and
maximum compression is the first kinetic-energy minimum after that (the
minimum ends once kinetic energy has risen 5 % above it plus 1 % of the start
value). Up to that moment a cube hitting a frictionless wall and two mirror
cubes hitting each other are the same continuum problem, so comparing the
loss there isolates the effect of the grid wall condition.

Usage: compression_loss.py TRACE.csv [...] [--markdown OUT.md]
Python 3 + NumPy only.
"""

from __future__ import annotations

import argparse
import csv
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np


@dataclass(frozen=True)
class Compression:
    e0: float
    impact_time: float
    max_time: float
    kinetic_left: float  # kinetic / E0 at maximum compression
    loss_at_max: float  # (E0 - E) / E0 at maximum compression
    loss_at_end: float  # (E0 - E) / E0 at the last sample
    end_time: float


def analyse(t: np.ndarray, e: np.ndarray, k: np.ndarray) -> Compression:
    k0 = k[0]
    hit = np.nonzero(k < 0.99 * k0)[0]
    if hit.size == 0:
        raise ValueError("no impact: kinetic energy never drops below 99 %")
    i0 = int(hit[0])
    m = i0
    for i in range(i0, len(k)):
        if k[i] < k[m]:
            m = i
        elif k[i] > k[m] * 1.05 + 0.01 * k0:
            break
    return Compression(
        e0=float(e[0]),
        impact_time=float(t[i0]),
        max_time=float(t[m]),
        kinetic_left=float(k[m] / e[0]),
        loss_at_max=float((e[0] - e[m]) / e[0]),
        loss_at_end=float((e[0] - e[-1]) / e[0]),
        end_time=float(t[-1]),
    )


def read(path: Path) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    with path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    col = lambda name: np.array([float(r[name]) for r in rows])  # noqa: E731
    return col("time_s"), col("total_J"), col("kinetic_J")


def report(paths: list[Path]) -> str:
    lines = [
        "| run | E0 (J) | impact (s) | max compression (s) | kinetic left "
        "| lost at max compression | lost at end (time) |",
        "|---|---:|---:|---:|---:|---:|---:|",
    ]
    for path in paths:
        c = analyse(*read(path))
        lines.append(
            f"| `{path.stem}` | {c.e0:.3f} | {c.impact_time:.3f} | {c.max_time:.3f} "
            f"| {c.kinetic_left:.1%} | {c.loss_at_max:.2%} "
            f"| {c.loss_at_end:.2%} ({c.end_time:.2f} s) |"
        )
    return "\n".join(lines) + "\n"


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("traces", nargs="+", type=Path)
    ap.add_argument("--markdown", type=Path)
    args = ap.parse_args(argv)
    text = report(args.traces)
    if args.markdown:
        args.markdown.write_text(text)
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
