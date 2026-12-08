#!/usr/bin/env python3
"""Paired before/after tables for fused grid dispatch (`+fused` labels).

Reads a run_bench.py output directory whose strategies include `<s>` and
`<s>+fused` and prints Markdown:
1. completed time (`--no-pass-timers` runs): per case, kernel and strategy the
   median ms/substep without and with fusion, the median of the per-block
   savings 1 - fused/plain (each block pairs the two runs), and the range;
2. CK per-pass medians (pass-timer runs), plain -> fused.

  python3 scripts/bench/fused_pairs.py <run_bench out dir>
"""

from __future__ import annotations

import argparse
import json
import pathlib
import re
import statistics
import sys

NAME = re.compile(r"b(\d+)__(\w+?)_c(\d+)__(q|ck)_(.+)__(timing|passes)\.json")
SUFFIX = "+fused"
PASSES = ("clear_grid", "material", "p2g", "grid_update", "g2p")


def load(raw: pathlib.Path) -> dict[tuple, dict]:
  out: dict[tuple, dict] = {}
  for f in sorted(raw.glob("*.json")):
    m = NAME.fullmatch(f.name)
    if m is None:
      continue
    block, scene, cells, kernel, label, kind = m.groups()
    out[(kind, scene, int(cells), kernel, label, int(block))] = json.loads(
        f.read_text(encoding="utf-8")
    )
  return out


def main() -> int:
  parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
  parser.add_argument("dir", type=pathlib.Path)
  args = parser.parse_args()
  data = load(args.dir / "raw")
  if not data:
    print(f"error: no run_bench JSONs in {args.dir / 'raw'}", file=sys.stderr)
    return 2

  keys = {(s, c, k, lab) for (_, s, c, k, lab, _) in data}
  cases = sorted({(s, c) for s, c, _, _ in keys}, key=lambda x: (x[1], x[0]))
  labels = {lab for *_, lab in keys}
  # Only strategies run both plain and fused (a plain-only label has no pair).
  bases = sorted(lab for lab in labels
                 if not lab.endswith(SUFFIX) and lab + SUFFIX in labels)
  blocks = sorted({b for *_, b in data})

  print("### Completed time (`--no-pass-timers`), plain vs fused\n")
  print("| Scene | Grid | Kernel | Strategy | Plain median (ms) | Fused median (ms)"
        " | Saving, median of blocks | Per-block savings |")
  print("|---|---|---|---|---:|---:|---:|---|")
  for scene, cells in cases:
    for kernel in ("q", "ck"):
      for base in bases:
        pairs = []
        for b in blocks:
          plain = data.get(("timing", scene, cells, kernel, base, b))
          fused = data.get(("timing", scene, cells, kernel, base + SUFFIX, b))
          if plain and fused:
            pairs.append((plain["ms_per_substep"], fused["ms_per_substep"]))
        if not pairs:
          continue
        savings = [100.0 * (1.0 - f / p) for p, f in pairs]
        print(
            f"| {scene} | {cells}^3 | {kernel.upper()} | {base} "
            f"| {statistics.median(p for p, _ in pairs):.4f} "
            f"| {statistics.median(f for _, f in pairs):.4f} "
            f"| {statistics.median(savings):+.1f} % "
            f"| {', '.join(f'{s:+.1f}' for s in savings)} |"
        )

  print("\n### CK per-pass medians (pass-timer runs, ms/substep), plain -> fused\n")
  print("| Scene | Grid | Strategy | " + " | ".join(PASSES) + " | bins_* |")
  print("|---|---|---|" + "---:|" * (len(PASSES) + 1))
  for scene, cells in cases:
    for base in bases:
      cells_out = []
      for name in (*PASSES, "bins_"):
        meds = []
        for label in (base, base + SUFFIX):
          vals = []
          for b in blocks:
            rec = data.get(("passes", scene, cells, "ck", label, b))
            if rec is None:
              continue
            passes = rec["passes"]
            if name == "bins_":
              vals.append(sum(v["per_substep_ms"] for k, v in passes.items()
                              if k.startswith("bins_")))
            else:
              vals.append(passes.get(name, {}).get("per_substep_ms", 0.0))
          meds.append(statistics.median(vals) if vals else float("nan"))
        cells_out.append(f"{meds[0]:.4f} -> {meds[1]:.4f}")
      print(f"| {scene} | {cells}^3 | {base} | " + " | ".join(cells_out) + " |")
  return 0


if __name__ == "__main__":
  sys.exit(main())
