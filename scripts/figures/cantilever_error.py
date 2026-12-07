#!/usr/bin/env python3
"""Plot static tip-deflection error from the recorded cantilever traces."""

import sys

sys.dont_write_bytecode = True

from _figure import COLORS, LABELS, RESULTS, ROOT, save, setup_plot
from matplotlib import pyplot as plt

# Use the experiment's existing whole-period estimator.
sys.path.insert(0, str(ROOT / "scripts" / "accuracy"))
from cantilever import Beam, analyse, read_trace

TRACE_DIR = RESULTS / "2026-12-05-cantilever" / "traces"
CELLS = (32, 64, 128)


def errors(kernel):
    beam = Beam(E=5e6, nu=0.3, rho=1000, g=9.81, length=0.5, height=0.125)
    ref_m = beam.timoshenko()
    errors_pct = []
    for cells in CELLS:
        time, tip = read_trace(TRACE_DIR / f"{kernel}-{cells}.csv")
        deflection_m = -analyse(time, tip).mean
        errors_pct.append(100 * (deflection_m / ref_m - 1))
    return errors_pct


def main():
    setup_plot()
    fig, ax = plt.subplots(figsize=(6.7, 4.0), layout="constrained")
    for kernel, marker in zip(LABELS, ("o", "D")):
        values = errors(kernel)
        ax.plot(CELLS, values, marker=marker, color=COLORS[kernel], linewidth=2,
                label=LABELS[kernel])
        for cells, error in zip(CELLS, values):
            ax.annotate(
                f"{error:+.1f}%", (cells, error), xytext=(6, 6),
                textcoords="offset points", ha="left", color=COLORS[kernel],
            )
    ax.set_title("Cantilever tip deflection under refinement", loc="left", pad=12)
    ax.set_xscale("log", base=2)
    ax.set_xticks(CELLS, [f"{cells}³" for cells in CELLS])
    ax.set_xlim(27, 151)
    ax.set_ylim(0, 32)
    ax.set_xlabel("Grid resolution (cells)")
    ax.set_ylabel("Tip-deflection error vs Timoshenko (%)")
    ax.grid(axis="y")
    ax.legend(loc="upper right", frameon=False)
    save(fig, "cantilever-error")


if __name__ == "__main__":
    main()
