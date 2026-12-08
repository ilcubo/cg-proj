#!/usr/bin/env python3
"""Plot CK / Q completed GPU time: same strategy (G-link) vs each at best plain."""

import sys

sys.dont_write_bytecode = True

from _figure import (
    CASES, COLORS, GPUS, PLAIN_STRATEGIES, benchmark_dir, completed_time, save,
    setup_plot,
)
from matplotlib import pyplot as plt

SHORT_LABELS = [
    f"{scene[:4] if len(scene) > 5 else scene}\n{cells}³"
    for scene, cells in CASES
]


def best_plain_time(gpu, case, kernel):
    directory = benchmark_dir(gpu, case[1])
    return min(
        completed_time(directory, case, kernel, strategy)
        for strategy in PLAIN_STRATEGIES[gpu]
    )


def main():
    setup_plot()
    fig, axes = plt.subplots(
        1, 2, figsize=(6.4, 2.55), sharey=True, layout="constrained"
    )
    positions = range(len(CASES))
    panels = (
        ("Same strategy (G-link)", False),
        ("Each kernel at its best plain strategy", True),
    )
    for ax, (title, use_best) in zip(axes, panels):
        ax.set_title(title, fontsize=8)
        ax.axhline(1.0, color=COLORS["q"], linewidth=1.3, label="Q parity (1.0)")
        for gpu, marker, offset, shade in zip(
            GPUS, ("o", "D"), (-0.15, 0.15), (COLORS["ck"], "#e89258")
        ):
            ratios = []
            for case in CASES:
                if use_best:
                    q_ms = best_plain_time(gpu, case, "q")
                    ck_ms = best_plain_time(gpu, case, "ck")
                else:
                    directory = benchmark_dir(gpu, case[1])
                    q_ms = completed_time(directory, case, "q", "glink")
                    ck_ms = completed_time(directory, case, "ck", "glink")
                ratios.append(ck_ms / q_ms)
            ax.scatter(
                [x + offset for x in positions], ratios, label=gpu, marker=marker,
                color=shade, edgecolors="#763218", linewidths=0.6, s=28, zorder=3,
            )
        ax.set_xticks(positions, SHORT_LABELS, fontsize=6.5)
        ax.set_ylim(0.45, 1.68)
        ax.grid(axis="y")

    axes[0].set_ylabel("CK / Q GPU time (<1: CK faster)")
    axes[0].text(0.02, 0.96, "Q faster ↑", transform=axes[0].transAxes,
                 ha="left", va="top", color=COLORS["q"], fontsize=6.5)
    axes[0].text(0.02, 0.04, "CK faster ↓", transform=axes[0].transAxes,
                 ha="left", va="bottom", color=COLORS["ck"], fontsize=6.5)
    handles, labels = axes[0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="outside lower center", ncol=3, frameon=False,
               columnspacing=1.2)
    save(fig, "time-ratio")


if __name__ == "__main__":
    main()
