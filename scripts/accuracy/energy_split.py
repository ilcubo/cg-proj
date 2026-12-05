#!/usr/bin/env python3
"""Split a run's energy loss into wall contact and free flight.

Reads a ckmpm --trace CSV (needs `min_wall_gap_m`) and classifies each
interval between two samples:

- flight: at both ends every particle is farther from every wall than the
  kernel's reach plus a margin, so no particle touches a constrained grid
  node during the interval; any energy lost there is bulk (transfer and time
  integration) dissipation;
- contact: everything else (wall contact plus the bulk dissipation that
  happens at the same time).

Reach: the distance from a wall plane within which a particle's stencil
includes a constrained node. Q: 1.5 dx (quadratic support). CK: the two grids
sit at +-dx/4, so the outermost constrained node is 0.25 dx inside the wall,
and the support is 1 dx: reach 0.75 dx.

Bulk dissipation also happens during contact, and its rate depends on how
strongly the body vibrates (highest right after an impact), so the contact
loss is an upper bound on what the walls take; subtracting the mean flight
rate x contact time was tried and is too sensitive to the margin to report.
The first contact episode (`first_impact`) compares kernels most directly:
both arrive in the same free-fall state.

Usage: energy_split.py TRACE.csv [...] --cells 32 [--domain 1.0]
       [--margin-cells 0.5] [--markdown OUT.md]
Kernel is read from the file stem (`<scene>-<q|ck>[-<cells>]`). Python 3 + NumPy only.
"""

from __future__ import annotations

import argparse
import csv
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np

REACH_CELLS = {"q": 1.5, "ck": 0.75}


@dataclass(frozen=True)
class Split:
    e0: float
    total_loss: float
    contact_loss: float
    flight_loss: float
    contact_time: float
    flight_time: float
    max_gain: float  # largest energy rise over one interval (J)

    @property
    def flight_rate(self) -> float:
        """Mean bulk dissipation rate in flight (W); nan without flight."""
        return self.flight_loss / self.flight_time if self.flight_time > 0 else np.nan


@dataclass(frozen=True)
class Impact:
    start: float  # s, first sample of the first contact episode
    end: float  # s, first sample of the flight that follows (or the last)
    kinetic_in: float  # J, kinetic energy at `start`
    loss: float  # J, total energy lost from `start` to `end`


def first_impact(
    t: np.ndarray, e: np.ndarray, kinetic: np.ndarray, gap: np.ndarray, threshold: float
) -> Impact | None:
    """The first contact episode: from the first interval that is not flight
    to the next flight interval. None if the run never touches a wall."""
    flight = (gap[:-1] > threshold) & (gap[1:] > threshold)
    contact = np.nonzero(~flight)[0]
    if contact.size == 0:
        return None
    i = int(contact[0])
    after = np.nonzero(flight[i:])[0]
    j = i + int(after[0]) if after.size else len(t) - 1
    return Impact(float(t[i]), float(t[j]), float(kinetic[i]), float(e[i] - e[j]))


def read_trace(path: Path) -> tuple[np.ndarray, np.ndarray, np.ndarray]:
    """(time_s, total_J, min_wall_gap_m) of a ckmpm --trace CSV."""
    with path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows or "min_wall_gap_m" not in rows[0]:
        raise ValueError(f"{path}: needs a --trace CSV with min_wall_gap_m")
    col = lambda name: np.array([float(r[name]) for r in rows])  # noqa: E731
    return col("time_s"), col("total_J"), col("min_wall_gap_m")


def read_kinetic(path: Path) -> np.ndarray:
    with path.open(newline="") as f:
        return np.array([float(r["kinetic_J"]) for r in csv.DictReader(f)])


def split(t: np.ndarray, e: np.ndarray, gap: np.ndarray, threshold: float) -> Split:
    """Classify intervals by `gap > threshold` at both ends (flight)."""
    flight = (gap[:-1] > threshold) & (gap[1:] > threshold)
    de = e[:-1] - e[1:]  # loss per interval (positive = lost)
    dt = np.diff(t)
    return Split(
        e0=float(e[0]),
        total_loss=float(e[0] - e[-1]),
        contact_loss=float(de[~flight].sum()),
        flight_loss=float(de[flight].sum()),
        contact_time=float(dt[~flight].sum()),
        flight_time=float(dt[flight].sum()),
        max_gain=float(max(0.0, -de.min())) if de.size else 0.0,
    )


def kernel_of(path: Path) -> str:
    """Kernel from a `<scene>-<q|ck>[-<cells>]` file stem."""
    for part in reversed(path.stem.split("-")[1:]):
        if part in REACH_CELLS:
            return part
    raise ValueError(f"{path}: file stem must be <scene>-<q|ck>[-<cells>]")


def report(paths: list[Path], dx: float, margin_cells: float) -> str:
    lines = [
        f"dx = {dx:g} m; flight = every particle farther than reach + "
        f"{margin_cells} dx from every wall at both ends of the interval "
        f"(reach: Q {REACH_CELLS['q']} dx, CK {REACH_CELLS['ck']} dx)",
        "",
        "| run | E0 (J) | lost | in contact | in flight | flight time (s) "
        "| mean loss rate in flight (W) | largest 1-interval gain (J) |",
        "|---|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for path in paths:
        k = kernel_of(path)
        t, e, gap = read_trace(path)
        s = split(t, e, gap, (REACH_CELLS[k] + margin_cells) * dx)
        pct = lambda x: f"{x:.2f} J ({x / s.e0:.1%})"  # noqa: E731
        lines.append(
            f"| `{path.stem}` | {s.e0:.2f} | {pct(s.total_loss)} "
            f"| {pct(s.contact_loss)} | {pct(s.flight_loss)} "
            f"| {s.flight_time:.3f} of {s.flight_time + s.contact_time:.3f} "
            f"| {s.flight_rate:.3f} | {s.max_gain:.2e} |"
        )
    lines += [
        "",
        "First contact episode (from the first interval that is not flight to the next flight):",
        "",
        "| run | contact (s) | kinetic energy in (J) | lost (J) | lost / kinetic in |",
        "|---|---|---:|---:|---:|",
    ]
    for path in paths:
        k = kernel_of(path)
        t, e, gap = read_trace(path)
        imp = first_impact(t, e, read_kinetic(path), gap,
                           (REACH_CELLS[k] + margin_cells) * dx)
        if imp is None:
            lines.append(f"| `{path.stem}` | none | | | |")
            continue
        lines.append(
            f"| `{path.stem}` | {imp.start:.3f}-{imp.end:.3f} | {imp.kinetic_in:.2f} "
            f"| {imp.loss:.2f} | {imp.loss / imp.kinetic_in:.1%} |"
        )
    return "\n".join(lines) + "\n"


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("traces", nargs="+", type=Path)
    ap.add_argument("--cells", type=int, required=True)
    ap.add_argument("--domain", type=float, default=1.0)
    ap.add_argument("--margin-cells", type=float, default=0.5)
    ap.add_argument("--markdown", type=Path)
    args = ap.parse_args(argv)
    text = report(args.traces, args.domain / args.cells, args.margin_cells)
    if args.markdown:
        args.markdown.write_text(text)
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
