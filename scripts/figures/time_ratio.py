#!/usr/bin/env python3
"""Plot CK / Q completed GPU time for every matched G-link case."""

import sys

sys.dont_write_bytecode = True

from _figure import CASES, COLORS, GPUS, benchmark_dir, completed_time, save, setup_plot
from matplotlib import pyplot as plt


def main():
    setup_plot()
    fig, ax = plt.subplots(figsize=(9.2, 4.0), layout="constrained")
    ax.axhline(1, color=COLORS["q"], linewidth=1.5, label="Q parity")
    positions = range(len(CASES))
    for gpu, marker, offset, shade in zip(
        GPUS, ("o", "D"), (-0.13, 0.13), (COLORS["ck"], "#dd783e")
    ):
        ratios = []
        for case in CASES:
            directory = benchmark_dir(gpu, case[1])
            q_ms = completed_time(directory, case, "q", "glink")
            ck_ms = completed_time(directory, case, "ck", "glink")
            ratios.append(ck_ms / q_ms)
        ax.scatter(
            [x + offset for x in positions], ratios, label=gpu, marker=marker,
            color=shade, edgecolors="#763218", linewidths=0.6, s=56, zorder=3,
        )

    ax.set_title("Matched simulation time with G-link", loc="left", pad=12)
    ax.set_ylabel("CK / Q completed GPU time (ratio)")
    ax.set_xlabel("Scene and grid size")
    ax.set_xticks(positions, [f"{scene}\n{cells}³" for scene, cells in CASES])
    ax.set_ylim(0.45, 1.12)
    ax.grid(axis="y")
    ax.legend(loc="lower left", frameon=False, ncol=3, fontsize=9)
    save(fig, "time-ratio")


if __name__ == "__main__":
    main()
