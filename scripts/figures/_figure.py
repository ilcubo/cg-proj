"""Shared benchmark inputs and export settings for the deliverable figures."""

import json
from pathlib import Path
from statistics import median

import matplotlib

matplotlib.use("Agg")

ROOT = Path(__file__).resolve().parents[2]
RESULTS = ROOT / "docs" / "results"
OUTPUT = ROOT / "deliverables" / "figures"

IRIS = RESULTS / "2026-12-08-intel-iris-xe-linux-campaign" / "bench"
RTX = RESULTS / "2026-12-08-rtx3050-laptop-windows-final" / "bench"
GPUS = ("Intel Iris Xe · Linux", "RTX 3050 Laptop · Windows")
COLORS = {"q": "#2564aa", "ck": "#bc4d16"}
LABELS = {"q": "Q", "ck": "CK"}

CASES = (
    ("block", 32),
    ("uniform", 32),
    ("clustered", 32),
    ("jelly", 32),
    ("uniform", 64),
    ("clustered", 64),
    ("uniform", 128),
    ("clustered", 128),
)
GRID_64_CASES = (("uniform", 64), ("clustered", 64))
STRATEGY_CASES = (("clustered", 32), *GRID_64_CASES, ("clustered", 128))
STRATEGIES = {
    "glink": "G-link",
    "gcoop": "G-coop (W=32)",
    "satom": "S-atom",
    "satomfx": "S-atom-fx (merged)",
    "satomfx-direct": "S-atom-fx (direct)",
}
PLAIN_STRATEGIES = {
    GPUS[0]: ("glink", "gcoop16", "gcoop", "satomfx", "satomfx-direct"),
    GPUS[1]: ("glink", "gcoop16", "gcoop", "satom", "satomfx", "satomfx-direct"),
}
PASSES = ("clear_grid", "material", "p2g", "grid_update", "g2p")


def benchmark_dir(gpu, cells):
    return IRIS if gpu == GPUS[0] else RTX


def records(directory, case, kernel, strategy, *, pass_timers=False):
    scene, cells = case
    kind = "passes" if pass_timers else "timing"
    pattern = f"b*__{scene}_c{cells}__{kernel}_{strategy}__{kind}.json"
    paths = sorted((directory / "raw").glob(pattern))
    if len(paths) != 5:
        raise ValueError(f"Expected five blocks for {directory.name}/raw/{pattern}")
    return [json.loads(path.read_text(encoding="utf-8")) for path in paths]


def completed_time(directory, case, kernel, strategy):
    return median(
        row["ms_per_substep"] for row in records(directory, case, kernel, strategy)
    )


def pass_times(directory, case, kernel, strategy):
    rows = records(directory, case, kernel, strategy, pass_timers=True)
    return {
        name: median(row["passes"][name]["per_substep_ms"] for row in rows)
        for name in rows[0]["passes"]
    }


def setup_plot():
    matplotlib.rcParams.update({
        "font.family": "DejaVu Sans",
        "font.size": 8,
        "axes.labelcolor": "#263749",
        "axes.spines.top": False,
        "axes.spines.right": False,
        "axes.edgecolor": "#a4b1bf",
        "axes.axisbelow": True,
        "axes.titleweight": "bold",
        "grid.color": "#dce4eb",
        "text.color": "#182b3e",
        "xtick.color": "#263749",
        "ytick.color": "#263749",
        "svg.hashsalt": "ckmpm-figures",
        "svg.fonttype": "path",
        "pdf.fonttype": 42,
    })


def save(figure, name):
    OUTPUT.mkdir(parents=True, exist_ok=True)
    svg = OUTPUT / f"{name}.svg"
    figure.savefig(svg, metadata={"Date": None})
    # Matplotlib can leave trailing spaces inside generated path data.
    lines = svg.read_text(encoding="utf-8").splitlines()
    svg.write_text("\n".join(line.rstrip() for line in lines) + "\n", encoding="utf-8")
    figure.savefig(
        OUTPUT / f"{name}.pdf",
        metadata={"CreationDate": None, "ModDate": None},
    )
    figure.savefig(OUTPUT / f"{name}.png", dpi=144)
