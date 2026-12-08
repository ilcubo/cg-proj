#!/usr/bin/env python3
"""Compare fixed P2G strategies using the cost of the whole GPU substep."""

import sys

sys.dont_write_bytecode = True

from _figure import (
    COLORS, GPUS, LABELS, STRATEGIES, STRATEGY_CASES, benchmark_dir,
    completed_time, save, setup_plot,
)
from matplotlib import pyplot as plt
from matplotlib.ticker import NullFormatter


def main():
    setup_plot()
    fig, axes = plt.subplots(1, 2, figsize=(6.4, 2.5), sharey=True, layout="constrained")
    markers = {
        "glink": "o",
        "gcoop": "s",
        "satom": "^",
        "satomfx": "P",
        "satomfx-direct": "v",
    }
    marker_offsets = {
        "glink": 0.08,
        "gcoop": -0.08,
        "satom": 0.04,
        "satomfx": 0.0,
        "satomfx-direct": -0.04,
    }
    cases = list(reversed(STRATEGY_CASES))
    for gpu, ax in zip(GPUS, axes):
        ax.set_title(gpu, fontsize=8)
        ax.set_xscale("log")
        ax.set_xlim(0.15, 42)
        ax.set_xticks((0.25, 1, 4, 16), ("0.25", "1", "4", "16"))
        ax.xaxis.set_minor_formatter(NullFormatter())
        ax.tick_params(axis="x", which="minor", bottom=False)
        ax.set_yticks(
            range(len(cases)), [f"{scene} {cells}³" for scene, cells in cases]
        )
        ax.set_ylim(-0.55, len(cases) - 0.45)
        ax.set_xlabel("GPU time (ms/substep)")
        ax.grid(axis="x")
        for y, case in enumerate(cases):
            ax.axhline(y, color="#e3eaf0", linewidth=0.75)
            directory = benchmark_dir(gpu, case[1])
            for kernel, offset in zip(LABELS, (0.17, -0.17)):
                values = {
                    strategy: completed_time(directory, case, kernel, strategy)
                    for strategy in STRATEGIES
                    if strategy != "satom" or gpu == GPUS[1]
                }
                ordered = sorted(values, key=values.get)
                ax.plot(
                    [values[strategy] for strategy in ordered],
                    [y + offset + marker_offsets[strategy] for strategy in ordered],
                    color=COLORS[kernel], alpha=0.45, linewidth=0.9,
                )
                for strategy, value in values.items():
                    ax.scatter(
                        value, y + offset + marker_offsets[strategy],
                        marker=markers[strategy],
                        color=COLORS[kernel], s=22, zorder=3,
                    )

    axes[0].text(0.98, 0.97, "S-atom unsupported", transform=axes[0].transAxes,
                 ha="right", va="top", color="#465b6f", fontsize=7)
    handles = [
        plt.Line2D([], [], color=COLORS[kernel], linewidth=3, label=LABELS[kernel])
        for kernel in LABELS
    ]
    handles.extend(
        plt.Line2D([], [], linestyle="none", color="#52687b",
                   marker=markers[strategy], markersize=5, label=label)
        for strategy, label in STRATEGIES.items()
    )
    fig.legend(handles=handles, loc="outside lower center", ncol=4, frameon=False,
               handlelength=1.4, columnspacing=0.9, fontsize=7)
    save(fig, "p2g-strategies")


if __name__ == "__main__":
    main()
