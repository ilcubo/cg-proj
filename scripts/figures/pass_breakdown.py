#!/usr/bin/env python3
"""Stack the G-link GPU pass medians for both 64³ scenes on both GPUs."""

import sys

sys.dont_write_bytecode = True

from _figure import (
    GPUS, GRID_64_CASES, LABELS, PASSES, benchmark_dir, pass_times, save,
    setup_plot,
)
from matplotlib import pyplot as plt
from matplotlib.patches import Patch

PASS_LABELS = ("Clear grid", "Material", "P2G", "Grid update", "G2P")
HATCHES = ("/", "-", "", "x", "\\")
SHADES = {
    "q": ("#d9e9f9", "#a8c9ed", "#2564aa", "#719fce", "#c5dcf3"),
    "ck": ("#fde6d7", "#f6bc99", "#bc4d16", "#df8c5f", "#f7d1bb"),
}


def main():
    setup_plot()
    fig, axes = plt.subplots(1, 2, figsize=(9.2, 4.5), sharey=True, layout="constrained")
    fig.suptitle("Where simulation time goes with G-link · 64³", x=0.07, ha="left")
    for gpu, ax in zip(GPUS, axes):
        ax.set_title(gpu, fontsize=10)
        ax.grid(axis="y")
        ax.set_xticks(
            (0, 1, 2.4, 3.4),
            ("Q\nuniform", "CK\nuniform", "Q\nclustered", "CK\nclustered"),
        )
        for case, origin in zip(GRID_64_CASES, (0, 2.4)):
            for kernel, offset in zip(LABELS, (0, 1)):
                medians = pass_times(benchmark_dir(gpu, case[1]), case, kernel, "glink")
                total = sum(medians[name] for name in PASSES)
                bottom = 0.0
                for name, shade, hatch in zip(PASSES, SHADES[kernel], HATCHES):
                    height = medians[name]
                    ax.bar(
                        origin + offset, height, bottom=bottom, width=0.75,
                        color=shade, hatch=hatch, edgecolor="#33495b", linewidth=0.4,
                    )
                    if name == "p2g":
                        ax.text(
                            origin + offset, bottom + height / 2, f"{height / total:.0%}",
                            ha="center", va="center", color="white", fontweight="bold",
                        )
                    bottom += height

    axes[0].set_ylabel("Median GPU pass time (ms/substep)")
    handles = [
        Patch(facecolor="#e3eaf0" if hatch else "#748699", edgecolor="#33495b",
              hatch=hatch, linewidth=0.4, label=label)
        for label, hatch in zip(PASS_LABELS, HATCHES)
    ]
    fig.legend(handles=handles, loc="outside lower center", ncol=len(handles), frameon=False)
    save(fig, "pass-breakdown")


if __name__ == "__main__":
    main()
