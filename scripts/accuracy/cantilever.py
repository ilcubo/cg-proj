#!/usr/bin/env python3
"""Cantilever accuracy: compare ckmpm --trace tip displacement with beam theory.

The `cantilever-small` scene (docs/methods/scenes.md) is a square beam, left
end held by the pinned plane, loaded by its own weight and released from rest.
Without damping the tip oscillates about the static deflection, so the static
value is estimated as the mean of tip_dy over a whole number of oscillation
periods. Also reported: the first-mode frequency and the amplitude decay
(numerical dissipation) per period.

Usage:
  cantilever.py TRACE.csv [TRACE.csv ...] [--E 5e6] [--nu 0.3] [--rho 1000]
                [--g 9.81] [--length 0.5] [--height 0.125] [--markdown OUT.md]

Each trace's label is its file stem (e.g. `q-32`). Python 3 + NumPy only.
"""

from __future__ import annotations

import argparse
import csv
import math
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np

# First root of 1 + cos(bL) cosh(bL) = 0 (clamped-free beam, first mode).
BETA1_L = 1.8751040687119611


@dataclass(frozen=True)
class Beam:
    E: float
    nu: float
    rho: float
    g: float
    length: float
    height: float  # square cross-section: width = height

    @property
    def area(self) -> float:
        return self.height * self.height

    @property
    def inertia(self) -> float:
        return self.height**4 / 12.0

    @property
    def load(self) -> float:
        """Self-weight per unit length q (N/m)."""
        return self.rho * self.g * self.area

    def euler_bernoulli(self) -> float:
        """Static tip deflection qL^4 / (8 E I) (m, positive down)."""
        return self.load * self.length**4 / (8.0 * self.E * self.inertia)

    def timoshenko(self) -> float:
        """Euler-Bernoulli plus the shear term qL^2 / (2 k G A).

        k = 10(1+nu)/(12+11nu) is Cowper's shear coefficient for a
        rectangular section. Matters here: L/h = 4 is a stubby beam.
        """
        shear_modulus = self.E / (2.0 * (1.0 + self.nu))
        kappa = 10.0 * (1.0 + self.nu) / (12.0 + 11.0 * self.nu)
        return self.euler_bernoulli() + self.load * self.length**2 / (
            2.0 * kappa * shear_modulus * self.area
        )

    def first_frequency(self) -> float:
        """Euler-Bernoulli first-mode frequency (Hz)."""
        return (
            BETA1_L**2
            / (2.0 * math.pi * self.length**2)
            * math.sqrt(self.E * self.inertia / (self.rho * self.area))
        )


@dataclass(frozen=True)
class Oscillation:
    mean: float  # mean tip displacement over whole periods (m, signed)
    frequency: float  # Hz, from mean-crossings; nan if < 1 period
    periods: int  # whole periods averaged over
    first_amplitude: float  # half peak-to-peak of the first period (m)
    last_amplitude: float  # half peak-to-peak of the last period (m)


def read_trace(path: Path) -> tuple[np.ndarray, np.ndarray]:
    """(time_s, tip_dy_m) columns of a ckmpm --trace CSV."""
    with path.open(newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows or "tip_dy_m" not in rows[0]:
        raise ValueError(f"{path}: not a ckmpm --trace CSV (no tip_dy_m column)")
    t = np.array([float(r["time_s"]) for r in rows])
    dy = np.array([float(r["tip_dy_m"]) for r in rows])
    return t, dy


def _upward_crossings(t: np.ndarray, y: np.ndarray, level: float) -> np.ndarray:
    """Times where y crosses `level` going up, linearly interpolated."""
    s = y - level
    idx = np.nonzero((s[:-1] < 0.0) & (s[1:] >= 0.0))[0]
    frac = -s[idx] / (s[idx + 1] - s[idx])
    return t[idx] + frac * (t[idx + 1] - t[idx])


def analyse(t: np.ndarray, dy: np.ndarray) -> Oscillation:
    """Mean, frequency and amplitude decay of a released-from-rest signal.

    The mean is refined twice: crossings of the current mean bound a whole
    number of periods, and the mean is recomputed over exactly that window
    (trapezoid rule, so uneven sampling is fine).
    """
    if t.size < 3:
        raise ValueError("need at least 3 samples")
    level = float(np.mean(dy))
    crossings = np.array([])
    for _ in range(3):
        crossings = _upward_crossings(t, dy, level)
        if crossings.size < 2:
            break
        mask = (t >= crossings[0]) & (t <= crossings[-1])
        tw, yw = t[mask], dy[mask]
        if tw.size < 2:
            break
        level = float(np.trapezoid(yw, tw) / (tw[-1] - tw[0]))
    periods = max(int(crossings.size) - 1, 0)
    if periods == 0:
        return Oscillation(level, math.nan, 0, math.nan, math.nan)
    frequency = periods / float(crossings[-1] - crossings[0])

    def amplitude(t0: float, t1: float) -> float:
        seg = dy[(t >= t0) & (t <= t1)]
        return 0.5 * float(seg.max() - seg.min()) if seg.size else math.nan

    return Oscillation(
        mean=level,
        frequency=frequency,
        periods=periods,
        first_amplitude=amplitude(crossings[0], crossings[1]),
        last_amplitude=amplitude(crossings[-2], crossings[-1]),
    )


def report(traces: list[Path], beam: Beam) -> str:
    eb, ti, f1 = beam.euler_bernoulli(), beam.timoshenko(), beam.first_frequency()
    lines = [
        f"Beam: L = {beam.length} m, h = b = {beam.height} m, E = {beam.E:g} Pa, "
        f"nu = {beam.nu}, rho = {beam.rho:g} kg/m^3, q = {beam.load:.5g} N/m",
        f"Euler-Bernoulli: delta = {eb * 1e3:.4f} mm, f1 = {f1:.4f} Hz; "
        f"Timoshenko (shear, Cowper k): delta = {ti * 1e3:.4f} mm",
        "",
        "| run | periods | mean tip deflection (mm) | vs E-B | vs Timoshenko "
        "| f1 (Hz) | vs E-B f1 | amplitude first -> last period (mm) |",
        "|---|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for path in traces:
        t, dy = read_trace(path)
        o = analyse(t, dy)
        delta = -o.mean
        lines.append(
            f"| `{path.stem}` | {o.periods} | {delta * 1e3:.4f} "
            f"| {delta / eb - 1.0:+.1%} | {delta / ti - 1.0:+.1%} "
            f"| {o.frequency:.4f} | {o.frequency / f1 - 1.0:+.1%} "
            f"| {o.first_amplitude * 1e3:.4f} -> {o.last_amplitude * 1e3:.4f} |"
        )
    return "\n".join(lines) + "\n"


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("traces", nargs="+", type=Path)
    ap.add_argument("--E", type=float, default=5e6)
    ap.add_argument("--nu", type=float, default=0.3)
    ap.add_argument("--rho", type=float, default=1000.0)
    ap.add_argument("--g", type=float, default=9.81)
    ap.add_argument("--length", type=float, default=0.5)
    ap.add_argument("--height", type=float, default=0.125)
    ap.add_argument("--markdown", type=Path)
    args = ap.parse_args(argv)
    beam = Beam(args.E, args.nu, args.rho, args.g, args.length, args.height)
    text = report(args.traces, beam)
    if args.markdown:
        args.markdown.write_text(text)
    sys.stdout.write(text)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
