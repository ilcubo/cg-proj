#!/usr/bin/env python3
"""Summarizes raw ckmpm benchmark JSONs per device into Markdown tables."""

from __future__ import annotations

import argparse
import collections
import json
import pathlib
from typing import Any

import numpy as np


PASS_ORDER = (
    "clear_grid",
    "material",
    "bins_clear",
    "bins_count",
    "bins_scan",
    "bins_fill",
    "p2g",
    "grid_update",
    "g2p",
)
BIN_PASSES = ("bins_clear", "bins_count", "bins_scan", "bins_fill")
# `gcoop` is G-coop at the default width 32; `gcoop<N>` other widths
# (run_bench.strategy_args); `gcser` the contiguous-serial ablation.
STRATEGY_ORDER = (
    "glink",
    "gcser",
    "gcoop8",
    "gcoop16",
    "gcoop",
    "gcoop64",
    "gcoop128",
    "satom",
    "satomfx-direct",
    "satomfx",
    "select",
)
KERNEL_ORDER = ("q", "ck")


def median_iqr(values: list[float]) -> tuple[float, float]:
  arr = np.asarray(values, dtype=np.float64)
  med = float(np.median(arr))
  q25, q75 = np.percentile(arr, [25.0, 75.0])
  return med, float(q75 - q25)


def strategy_label(rec: dict[str, Any]) -> str:
  """Bench-record strategy label: G-coop at a non-default width becomes
  `gcoop<W>` (matches run_bench.strategy_args); records without
  `coop_width` predate the width option and ran at 32; runs with
  `--strategy select` are `select` whatever they picked; runs with
  `--fuse-grids` get a `+fused` suffix."""
  suffix = "+fused" if rec.get("fuse_grids") else ""
  if rec.get("selection"):
    return "select" + suffix
  strategy = str(rec["strategy"])
  width = int(rec.get("coop_width", 32))
  if strategy == "gcoop" and width != 32:
    return f"gcoop{width}" + suffix
  if strategy == "satomfx" and rec.get("fx_subgroup") is False:
    return "satomfx-direct" + suffix
  return strategy + suffix


def load_directories(
    dirs: list[pathlib.Path],
) -> dict[tuple[str, str, str], dict[str, Any]]:
  groups: dict[tuple[str, str, str], dict[str, Any]] = {}
  for d in dirs:
    manifest_path = d / "manifest.json"
    manifest = (
        json.loads(manifest_path.read_text(encoding="utf-8"))
        if manifest_path.is_file()
        else {}
    )
    raw_dir = d / "raw"
    json_files = sorted(raw_dir.glob("*.json")) if raw_dir.is_dir() else sorted(d.glob("*.json"))
    for jf in json_files:
      rec = json.loads(jf.read_text(encoding="utf-8"))
      if "ms_per_substep" not in rec or "kernel" not in rec:
        continue
      rec["strategy"] = strategy_label(rec)
      dev_key = (
          str(rec.get("device", "unknown")),
          str(rec.get("os", "unknown")),
          str(rec.get("driver", "unknown")),
      )
      bucket = groups.setdefault(
          dev_key,
          {"manifests": [], "timing": [], "passes": []},
      )
      if manifest and manifest not in bucket["manifests"]:
        bucket["manifests"].append(manifest)
      if rec.get("pass_timers"):
        bucket["passes"].append(rec)
      else:
        bucket["timing"].append(rec)
  return groups


def sort_cases(cases: set[tuple[str, int]]) -> list[tuple[str, int]]:
  scene_rank = {
      "block": 0,
      "uniform": 1,
      "clustered": 2,
      "jelly": 3,
      "cantilever": 4,
      "cantilever-small": 5,
  }
  return sorted(cases, key=lambda sc: (sc[1], scene_rank.get(sc[0], 99), sc[0]))


def render_device_report(
    dev_key: tuple[str, str, str], data: dict[str, Any]
) -> str:
  device, os_name, driver = dev_key
  manifests = data["manifests"]
  timing_recs: list[dict[str, Any]] = data["timing"]
  passes_recs: list[dict[str, Any]] = data["passes"]

  lines: list[str] = []
  lines.append(f"## Device: {device} ({os_name})")
  lines.append("")
  lines.append(f"- **Driver:** `{driver}`")
  if manifests:
    m0 = manifests[0]
    lines.append(f"- **Status:** {m0.get('status_label', 'unknown')}")
    lines.append(f"- **Date (UTC):** {m0.get('date', 'unknown')}")
    git = m0.get("git", {})
    dirty = " (dirty)" if git.get("dirty") else ""
    lines.append(f"- **Commit:** `{git.get('commit', 'unknown')}`{dirty}")
    lines.append(f"- **Power mode:** `{m0.get('power_mode', 'unknown')}`")
    lines.append(f"- **Host hash:** `{m0.get('host_hash', 'unknown')}`")
    dm = m0.get("device_meta", {})
    lines.append(
        f"- **VK_EXT_shader_atomic_float (`shaderBufferFloat32AtomicAdd`):** "
        f"`{dm.get('float32_atomic_add', 'unknown')}`"
    )
    skipped = m0.get("skipped_strategies", {})
    if skipped:
      for st, reason in skipped.items():
        lines.append(f"- **Skipped strategy `{st}`:** {reason}")
  lines.append("")

  # Group timing records by (scene, cells, kernel, strategy).
  timing_by_cfg: dict[tuple[str, int, str, str], list[dict[str, Any]]] = (
      collections.defaultdict(list)
  )
  cases_set: set[tuple[str, int]] = set()
  present_strategies: list[str] = []
  for r in timing_recs:
    sc = (str(r["scene"]), int(r["cells"]))
    cases_set.add(sc)
    cfg = (sc[0], sc[1], str(r["kernel"]), str(r["strategy"]))
    timing_by_cfg[cfg].append(r)
    if str(r["strategy"]) not in present_strategies:
      present_strategies.append(str(r["strategy"]))
  strategies = [s for s in STRATEGY_ORDER if s in present_strategies]
  for s in present_strategies:
    if s not in strategies:
      strategies.append(s)

  cases = sort_cases(cases_set)

  # 1. Completed ms/substep table.
  lines.append("### 1. Completed simulation time (`--no-pass-timers`)")
  lines.append("")
  lines.append(
      "| Scene | Grid | Particles | Steps | Kernel | Strategy | Median ms/substep | IQR ms | Total GPU ms (med) | GPU mem (MiB) | n |"
  )
  lines.append("|---|---:|---:|---:|---|---|---:|---:|---:|---:|---:|")
  med_timing: dict[tuple[str, int, str, str], float] = {}
  for scene, cells in cases:
    for kernel in KERNEL_ORDER:
      for strat in strategies:
        recs = timing_by_cfg.get((scene, cells, kernel, strat), [])
        if not recs:
          continue
        vals = [float(r["ms_per_substep"]) for r in recs]
        med, iqr = median_iqr(vals)
        med_timing[(scene, cells, kernel, strat)] = med
        tot_med, _ = median_iqr(
            [float(r.get("total_gpu_ms", float(r["ms_per_substep"]) * int(r["steps"]))) for r in recs]
        )
        mem_mib = float(recs[0].get("gpu_memory_bytes", 0)) / (1024.0 * 1024.0)
        lines.append(
            f"| {scene} | {cells}^3 | {int(recs[0]['particles'])} | "
            f"{int(recs[0]['steps'])} | {kernel} | {strat} | "
            f"{med:.4f} | {iqr:.4f} | {tot_med:.1f} | {mem_mib:.2f} | {len(recs)} |"
        )
  lines.append("")

  # 2. Q vs CK per strategy.
  lines.append("### 2. Kernel comparison (Q vs CK, same Δx, dt, and strategy)")
  lines.append("")
  lines.append(
      "| Scene | Grid | Strategy | Q median (ms) | CK median (ms) | Q / CK ratio | CK savings |"
  )
  lines.append("|---|---|---|---:|---:|---:|---:|")
  for scene, cells in cases:
    for strat in strategies:
      q_val = med_timing.get((scene, cells, "q", strat))
      ck_val = med_timing.get((scene, cells, "ck", strat))
      if q_val is None or ck_val is None:
        continue
      ratio = q_val / ck_val
      savings = (q_val - ck_val) / q_val * 100.0
      lines.append(
          f"| {scene} | {cells}^3 | {strat} | {q_val:.4f} | {ck_val:.4f} | "
          f"{ratio:.3f}x | {savings:+.1f}% |"
      )
  lines.append("")

  # 3. Headline Q vs CK (best strategy per kernel).
  lines.append("### 3. Headline Q vs CK (each kernel at its best strategy)")
  lines.append("")
  lines.append(
      "| Scene | Grid | Q best strategy | Q median (ms) | CK best strategy | CK median (ms) | Q_best / CK_best | CK savings |"
  )
  lines.append("|---|---|---|---:|---|---:|---:|---:|")
  best_64_savings: list[tuple[str, float]] = []
  for scene, cells in cases:
    q_cands = [
        (med_timing[(scene, cells, "q", s)], s)
        for s in strategies
        if (scene, cells, "q", s) in med_timing
    ]
    ck_cands = [
        (med_timing[(scene, cells, "ck", s)], s)
        for s in strategies
        if (scene, cells, "ck", s) in med_timing
    ]
    if not q_cands or not ck_cands:
      continue
    q_best, q_s = min(q_cands)
    ck_best, ck_s = min(ck_cands)
    ratio = q_best / ck_best
    savings = (q_best - ck_best) / q_best * 100.0
    if cells == 64:
      best_64_savings.append((scene, savings))
    lines.append(
        f"| {scene} | {cells}^3 | {q_s} | {q_best:.4f} | {ck_s} | "
        f"{ck_best:.4f} | {ratio:.3f}x | {savings:+.1f}% |"
    )
  lines.append("")

  # Group pass-timer records.
  passes_by_cfg: dict[tuple[str, int, str, str], list[dict[str, Any]]] = (
      collections.defaultdict(list)
  )
  for r in passes_recs:
    cfg = (str(r["scene"]), int(r["cells"]), str(r["kernel"]), str(r["strategy"]))
    passes_by_cfg[cfg].append(r)

  pass_medians: dict[tuple[str, int, str, str], dict[str, float]] = {}
  for cfg, recs in passes_by_cfg.items():
    pm: dict[str, float] = {}
    for pname in PASS_ORDER:
      vals = [
          float(r["passes"][pname]["per_substep_ms"])
          for r in recs
          if pname in r.get("passes", {})
      ]
      if vals:
        pm[pname], _ = median_iqr(vals)
    pass_medians[cfg] = pm

  # 4. P2G strategy comparison vs G-link.
  lines.append("### 4. P2G strategy speedup vs G-link")
  lines.append("")
  lines.append(
      "| Scene | Grid | Kernel | Strategy | G-link `p2g` (ms) | Strat `p2g` (ms) | `p2g` speedup | Strat `p2g+bins` (ms) | `p2g+bins` speedup | Total speedup |"
  )
  lines.append("|---|---|---|---:|---:|---:|---:|---:|---:|---:|")
  best_p2g_pass_speedup = 0.0
  best_p2g_pass_cfg = "none"
  for scene, cells in cases:
    for kernel in KERNEL_ORDER:
      base_pm = pass_medians.get((scene, cells, kernel, "glink"), {})
      base_p2g = base_pm.get("p2g")
      base_tot = med_timing.get((scene, cells, kernel, "glink"))
      if base_p2g is None or base_tot is None:
        continue
      for strat in strategies:
        if strat == "glink":
          continue
        pm = pass_medians.get((scene, cells, kernel, strat), {})
        sp2g = pm.get("p2g")
        stot = med_timing.get((scene, cells, kernel, strat))
        if sp2g is None or stot is None:
          continue
        bins_ms = sum(pm.get(b, 0.0) for b in BIN_PASSES)
        p2g_plus_bins = sp2g + bins_ms
        p2g_spd = base_p2g / sp2g
        if p2g_spd > best_p2g_pass_speedup:
          best_p2g_pass_speedup = p2g_spd
          best_p2g_pass_cfg = f"{scene}@{cells} {kernel}/{strat}"
        p2g_bins_spd = base_p2g / p2g_plus_bins
        tot_spd = base_tot / stot
        lines.append(
            f"| {scene} | {cells}^3 | {kernel} | {strat} | {base_p2g:.4f} | "
            f"{sp2g:.4f} | {p2g_spd:.3f}x | {p2g_plus_bins:.4f} | "
            f"{p2g_bins_spd:.3f}x | {tot_spd:.3f}x |"
        )
  lines.append("")

  # 5. Per-pass breakdown.
  lines.append("### 5. Per-pass GPU breakdown (median ms/substep, pass-timer runs)")
  lines.append("")
  lines.append(
      "| Scene | Grid | Kernel | Strategy | clear | material | bins_clr | bins_cnt | bins_scan | bins_fill | p2g | grid_upd | g2p | Sum (ms) |"
  )
  lines.append("|---|---|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
  for scene, cells in cases:
    for kernel in KERNEL_ORDER:
      for strat in strategies:
        pm = pass_medians.get((scene, cells, kernel, strat))
        if not pm:
          continue
        vals = [pm.get(p, 0.0) for p in PASS_ORDER]
        tot = sum(vals)
        cells_str = " | ".join(f"{v:.4f}" for v in vals)
        lines.append(
            f"| {scene} | {cells}^3 | {kernel} | {strat} | {cells_str} | {tot:.4f} |"
        )
  lines.append("")

  # 6. Spec section 9 success criteria check.
  lines.append("### 6. Spec §9 performance criteria check (this device only)")
  lines.append("")
  p2g_met = best_p2g_pass_speedup >= 1.2
  lines.append(
      f"- **P2G pass >= 1.2x faster than G-link on >= 1 scene:** "
      f"**{'MET' if p2g_met else 'NOT MET'}** "
      f"(best `p2g`-only speedup: {best_p2g_pass_speedup:.3f}x on {best_p2g_pass_cfg})"
  )
  if best_64_savings:
    all_met_64 = all(s >= 10.0 for _, s in best_64_savings)
    any_met_64 = any(s >= 10.0 for _, s in best_64_savings)
    detail = ", ".join(f"{sc}: {sv:+.1f}%" for sc, sv in best_64_savings)
    lines.append(
        f"- **CK vs Q >= 10% lower ms/substep at 64^3 (headline best):** "
        f"**{'MET' if all_met_64 else ('PARTIAL' if any_met_64 else 'NOT MET')}** "
        f"({detail})"
    )
  else:
    lines.append(
        "- **CK vs Q >= 10% lower ms/substep at 64^3:** not measured in this dataset"
    )
  lines.append("")
  return "\n".join(lines)


def main() -> int:
  parser = argparse.ArgumentParser(
      description="Generate per-device Markdown benchmark report from raw ckmpm JSONs."
  )
  parser.add_argument(
      "--input",
      nargs="+",
      type=pathlib.Path,
      required=True,
      help="One or more benchmark output directories containing manifest.json and raw/",
  )
  parser.add_argument(
      "--out",
      type=pathlib.Path,
      default=None,
      help="Output Markdown file (default: stdout)",
  )
  args = parser.parse_args()

  groups = load_directories(args.input)
  if not groups:
    raise SystemExit("error: no benchmark JSON records found")

  sections = ["# Benchmark Report (Per Device — Never Pooled)", ""]
  for dev_key in sorted(groups.keys()):
    sections.append(render_device_report(dev_key, groups[dev_key]))
  report = "\n".join(sections)

  if args.out is not None:
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(report, encoding="utf-8")
    print(f"wrote {args.out}")
  else:
    print(report)
  return 0


if __name__ == "__main__":
  raise SystemExit(main())
