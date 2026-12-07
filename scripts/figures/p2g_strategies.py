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
    fig, axes = plt.subplots(1, 2, figsize=(9.5, 4.7), sharey=True, layout="constrained")
    fig.suptitle("P2G strategy changes the cost of the whole substep", x=0.07, ha="left")
    markers = {"glink": "o", "gcoop": "s", "satom": "^"}
    marker_offsets = {"glink": 0.08, "gcoop": -0.08, "satom": 0}
    cases = list(reversed(STRATEGY_CASES))
    for gpu, ax in zip(GPUS, axes):
        ax.set_title(gpu, fontsize=10)
        ax.set_xscale("log")
        ax.set_xlim(0.19, 45)
        ax.set_xticks((0.25, 0.5, 1, 2, 4, 8, 16, 32),
                      ("0.25", "0.5", "1", "2", "4", "8", "16", "32"))
        ax.xaxis.set_minor_formatter(NullFormatter())
        ax.tick_params(axis="x", which="minor", bottom=False)
        ax.set_yticks(
            range(len(cases)), [f"{scene} {cells}³" for scene, cells in cases]
        )
        ax.set_ylim(-0.55, len(cases) - 0.45)
        ax.set_xlabel("Median completed GPU time (ms/substep)")
        ax.grid(axis="x")
        for y, case in enumerate(cases):
            ax.axhline(y, color="#e3eaf0", linewidth=0.75)
            directory = benchmark_dir(gpu, case[1])
            for kernel, offset in zip(LABELS, (0.15, -0.15)):
                values = {
                    strategy: completed_time(directory, case, kernel, strategy)
                    for strategy in STRATEGIES
                    if strategy != "satom" or gpu == GPUS[1]
                }
                ordered = sorted(values, key=values.get)
                ax.plot(
                    [values[strategy] for strategy in ordered],
                    [y + offset + marker_offsets[strategy] for strategy in ordered],
                    color=COLORS[kernel], alpha=0.5, linewidth=1,
                )
                for strategy, value in values.items():
                    ax.scatter(
                        value, y + offset + marker_offsets[strategy], marker=markers[strategy],
                        color=COLORS[kernel], s=47, zorder=3,
                    )

    axes[0].text(0.98, 0.97, "S-atom unsupported", transform=axes[0].transAxes,
                 ha="right", va="top", color="#465b6f", fontsize=9)
    handles = [
        plt.Line2D([], [], color=COLORS[kernel], linewidth=3, label=LABELS[kernel])
        for kernel in LABELS
    ]
    handles.extend(
        plt.Line2D([], [], linestyle="none", color="#52687b",
                   marker=markers[strategy], label=label)
        for strategy, label in STRATEGIES.items()
    )
    fig.legend(handles=handles, loc="outside lower center", ncol=len(handles), frameon=False)
    save(fig, "p2g-strategies")


if __name__ == "__main__":
    main()
