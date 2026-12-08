#!/usr/bin/env python3
"""Paired, randomized-block benchmark runner for ckmpm (spec section 8)."""

from __future__ import annotations

import argparse
import datetime as dt
import hashlib
import json
import math
import pathlib
import platform
import random
import socket
import subprocess
import sys
from typing import Any


ALL_STRATEGIES = ("glink", "gcoop", "satom")
# Ablation labels (not in `auto`): `gcser` (contiguous bins, serial) and
# `gcoop<N>` (G-coop with N threads per node). Plain `gcoop` always runs at
# W = 32 (passed explicitly: ckmpm's own default is 16 for CK since 2026-12-06),
# so `gcoop` means the same thing in every results directory.
# `select` runs `--strategy select` (init-time selector; its record carries the
# selection's probes and overhead).
# A `+fused` suffix (`glink+fused`, `gcoop16+fused`) adds `--fuse-grids`: one
# dispatch over both CK grids per pass. Paired with the plain label in the same
# blocks it is the before/after of dropping the barrier between the grids.
FUSED_SUFFIX = "+fused"
COOP_WIDTHS = (8, 16, 32, 64, 128)
# `satomfx`: S-atom with fixed-point int32 atomics and subgroup merging (runs
# without float atomics, e.g. on Iris Xe); `satomfx-direct` the same without
# merging (ablation; identical results).
FX_LABELS = {
    "satomfx": ["--strategy", "satomfx"],
    "satomfx-direct": ["--strategy", "satomfx", "--fx-no-subgroup"],
}


def strategy_args(label: str) -> list[str]:
  """ckmpm arguments for a strategy label: `gcoop16` -> --strategy gcoop
  --coop-width 16; `gcoop` -> --strategy gcoop --coop-width 32; a `+fused`
  suffix adds --fuse-grids."""
  if label.endswith(FUSED_SUFFIX):
    base = label.removesuffix(FUSED_SUFFIX)
    if FUSED_SUFFIX in base:
      raise ValueError(f"'{label}': at most one '{FUSED_SUFFIX}' suffix")
    return strategy_args(base) + ["--fuse-grids"]
  if label in FX_LABELS:
    return list(FX_LABELS[label])
  if label == "gcoop":
    return ["--strategy", "gcoop", "--coop-width", "32"]
  if label.startswith("gcoop") and label != "gcoop":
    width = label.removeprefix("gcoop")
    if not width.isdigit() or int(width) not in COOP_WIDTHS:
      raise ValueError(f"bad G-coop width in '{label}' (allowed: {COOP_WIDTHS})")
    return ["--strategy", "gcoop", "--coop-width", width]
  if label not in ALL_STRATEGIES + ("gcser", "select") or FUSED_SUFFIX in label:
    raise ValueError(f"unknown strategy '{label}'")
  return ["--strategy", label]
DEFAULT_CASES = ("block:32", "uniform:32", "clustered:32", "jelly:32")


def detect_power_mode() -> str:
  sys_name = platform.system()
  if sys_name == "Linux":
    profile = pathlib.Path("/sys/firmware/acpi/platform_profile")
    if profile.is_file():
      try:
        text = profile.read_text(encoding="utf-8").strip()
        if text:
          return text
      except OSError:
        pass
    try:
      res = subprocess.run(
          ["powerprofilesctl", "get"],
          capture_output=True,
          text=True,
          timeout=3,
          check=False,
      )
      if res.returncode == 0 and res.stdout.strip():
        return res.stdout.strip()
    except (OSError, subprocess.SubprocessError):
      pass
  return "unknown"


def git_info(repo_dir: pathlib.Path) -> dict[str, Any]:
  commit = "unknown"
  dirty = False
  try:
    c = subprocess.run(
        ["git", "rev-parse", "HEAD"],
        cwd=repo_dir,
        capture_output=True,
        text=True,
        timeout=5,
        check=False,
    )
    if c.returncode == 0:
      commit = c.stdout.strip()
    s = subprocess.run(
        ["git", "status", "--porcelain"],
        cwd=repo_dir,
        capture_output=True,
        text=True,
        timeout=5,
        check=False,
    )
    if s.returncode == 0:
      dirty = bool(s.stdout.strip())
  except (OSError, subprocess.SubprocessError):
    pass
  return {"commit": commit, "dirty": dirty}


def host_hash() -> str:
  name = socket.gethostname().encode("utf-8", errors="replace")
  return hashlib.sha256(name).hexdigest()[:12]


def parse_case(spec: str) -> tuple[str, int]:
  if ":" not in spec:
    raise ValueError(f"case '{spec}' must be '<scene>:<cells>'")
  scene, cells_str = spec.split(":", 1)
  cells = int(cells_str)
  if cells <= 0:
    raise ValueError(f"cells must be positive in '{spec}'")
  return scene, cells


def run_once(
    binary: pathlib.Path,
    kernel: str,
    strategy: str,
    scene: str,
    cells: int,
    steps: int,
    warmup: int,
    bench_path: pathlib.Path,
    pass_timers: bool,
    adapter: str | None,
) -> tuple[int, str, str, dict[str, Any] | None]:
  cmd = [
      str(binary),
      "--run",
      "--kernel",
      kernel,
      *strategy_args(strategy),
      "--scene",
      scene,
      "--cells",
      str(cells),
      "--steps",
      str(steps),
      "--warmup",
      str(warmup),
      "--bench",
      str(bench_path),
  ]
  if not pass_timers:
    cmd.append("--no-pass-timers")
  if adapter:
    cmd.extend(["--adapter", adapter])
  proc = subprocess.run(cmd, capture_output=True, text=True, check=False)
  data: dict[str, Any] | None = None
  if proc.returncode == 0 and bench_path.is_file():
    data = json.loads(bench_path.read_text(encoding="utf-8"))
  return proc.returncode, proc.stdout, proc.stderr, data


def probe_strategies(
    binary: pathlib.Path,
    requested: list[str],
    adapter: str | None,
    probe_dir: pathlib.Path,
) -> tuple[list[str], dict[str, str], dict[str, Any]]:
  supported: list[str] = []
  skipped: dict[str, str] = {}
  device_meta: dict[str, Any] = {}
  for strat in requested:
    probe_json = probe_dir / f"probe_{strat}.json"
    rc, _, err, data = run_once(
        binary=binary,
        kernel="q",
        strategy=strat,
        scene="block",
        cells=32,
        steps=1,
        warmup=0,
        bench_path=probe_json,
        pass_timers=False,
        adapter=adapter,
    )
    if probe_json.exists():
      probe_json.unlink()
    if rc == 0 and data is not None:
      supported.append(strat)
      if not device_meta:
        device_meta = {
            "device": data.get("device", "unknown"),
            "driver": data.get("driver", "unknown"),
            "os": data.get("os", "unknown"),
            "float32_atomic_add": data.get("float32_atomic_add", False),
            "placeholder_physics": data.get("placeholder_physics", False),
        }
    else:
      reason = err.strip() or f"exit code {rc}"
      skipped[strat] = reason
      print(f"[probe] skipping strategy '{strat}': {reason}", file=sys.stderr)
  if not supported:
    raise RuntimeError("no supported P2G strategies found")
  return supported, skipped, device_meta


def calibrate_steps(
    binary: pathlib.Path,
    cases: list[tuple[str, int]],
    kernels: list[str],
    strategies: list[str],
    warmup: int,
    min_gpu_ms: float,
    adapter: str | None,
    probe_dir: pathlib.Path,
) -> dict[str, int]:
  steps_by_case: dict[str, int] = {}
  for scene, cells in cases:
    case_key = f"{scene}:{cells}"
    min_ms_per_substep = float("inf")
    for kernel in kernels:
      for strat in strategies:
        pjson = probe_dir / f"cal_{scene}_{cells}_{kernel}_{strat}.json"
        rc, _, err, data = run_once(
            binary=binary,
            kernel=kernel,
            strategy=strat,
            scene=scene,
            cells=cells,
            steps=32,
            warmup=min(warmup, 16),
            bench_path=pjson,
            pass_timers=False,
            adapter=adapter,
        )
        if pjson.exists():
          pjson.unlink()
        if rc != 0 or data is None:
          raise RuntimeError(
              f"calibration failed on {case_key} ({kernel}, {strat}): {err.strip()}"
          )
        ms = float(data["ms_per_substep"])
        if ms > 0.0:
          min_ms_per_substep = min(min_ms_per_substep, ms)
    if not math.isfinite(min_ms_per_substep) or min_ms_per_substep <= 0.0:
      chosen = 256
    else:
      raw_steps = math.ceil(min_gpu_ms / min_ms_per_substep)
      rounded = ((raw_steps + 15) // 16) * 16
      chosen = max(32, min(4096, rounded))
    steps_by_case[case_key] = chosen
    print(
        f"[calibrate] {case_key}: fastest pilot {min_ms_per_substep:.4f} "
        f"ms/substep -> steps={chosen}"
    )
  return steps_by_case


def main() -> int:
  parser = argparse.ArgumentParser(
      description="Run paired randomized-block benchmarks for ckmpm."
  )
  parser.add_argument(
      "--binary",
      type=pathlib.Path,
      required=True,
      help="Path to the release ckmpm executable",
  )
  parser.add_argument(
      "--out-dir",
      type=pathlib.Path,
      required=True,
      help="Directory to write manifest.json and raw/*.json",
  )
  parser.add_argument(
      "--blocks",
      type=int,
      default=5,
      help="Number of randomized paired blocks (default: 5)",
  )
  parser.add_argument(
      "--seed",
      type=int,
      default=42,
      help="RNG seed for block shuffling (default: 42)",
  )
  parser.add_argument(
      "--warmup",
      type=int,
      default=32,
      help="Warm-up substeps per run before timing (default: 32)",
  )
  parser.add_argument(
      "--min-gpu-ms",
      type=float,
      default=500.0,
      help="Target minimum GPU time per run in ms when calibrating steps (default: 500)",
  )
  parser.add_argument(
      "--steps",
      type=int,
      default=None,
      help="Fixed substep count for all runs (disables per-case calibration)",
  )
  parser.add_argument(
      "--cases",
      nargs="+",
      default=list(DEFAULT_CASES),
      help="Cases as <scene>:<cells> (default: block:32 uniform:32 clustered:32 jelly:32)",
  )
  parser.add_argument(
      "--kernels",
      nargs="+",
      default=["q", "ck"],
      choices=["q", "ck"],
      help="Kernels to benchmark (default: q ck)",
  )
  parser.add_argument(
      "--strategies",
      nargs="+",
      default=["auto"],
      help="Strategies to benchmark or 'auto' to probe all supported (default: auto)",
  )
  parser.add_argument(
      "--adapter",
      type=str,
      default=None,
      help="Optional --adapter substring passed to ckmpm",
  )
  parser.add_argument(
      "--preliminary",
      action="store_true",
      help="Tag results as 'preliminary (pre-validation)'",
  )
  args = parser.parse_args()

  binary = args.binary.resolve()
  if not binary.is_file():
    print(f"error: binary not found: {binary}", file=sys.stderr)
    return 2

  cases = [parse_case(c) for c in args.cases]
  out_dir: pathlib.Path = args.out_dir
  raw_dir = out_dir / "raw"
  raw_dir.mkdir(parents=True, exist_ok=True)

  req_strategies = (
      list(ALL_STRATEGIES) if args.strategies == ["auto"] else args.strategies
  )
  supported_strategies, skipped_strategies, device_meta = probe_strategies(
      binary=binary,
      requested=req_strategies,
      adapter=args.adapter,
      probe_dir=raw_dir,
  )

  if args.steps is not None:
    steps_by_case = {f"{s}:{c}": args.steps for s, c in cases}
  else:
    steps_by_case = calibrate_steps(
        binary=binary,
        cases=cases,
        kernels=args.kernels,
        strategies=supported_strategies,
        warmup=args.warmup,
        min_gpu_ms=args.min_gpu_ms,
        adapter=args.adapter,
        probe_dir=raw_dir,
    )

  configs = [
      (scene, cells, kernel, strat)
      for scene, cells in cases
      for kernel in args.kernels
      for strat in supported_strategies
  ]

  rng = random.Random(args.seed)
  block_orders: list[list[dict[str, Any]]] = []
  total_runs = args.blocks * len(configs)
  done = 0

  for block in range(args.blocks):
    order = list(configs)
    rng.shuffle(order)
    block_orders.append([
        {"scene": s, "cells": c, "kernel": k, "strategy": st}
        for s, c, k, st in order
    ])
    for scene, cells, kernel, strat in order:
      done += 1
      steps = steps_by_case[f"{scene}:{cells}"]
      tag = f"b{block:02d}__{scene}_c{cells}__{kernel}_{strat}"
      timing_path = raw_dir / f"{tag}__timing.json"
      passes_path = raw_dir / f"{tag}__passes.json"

      print(
          f"[{done}/{total_runs}] block={block} {scene}@{cells} {kernel}/{strat} "
          f"(steps={steps}, warmup={args.warmup})"
      )
      for pass_timers, dest in ((False, timing_path), (True, passes_path)):
        rc, out, err, data = run_once(
            binary=binary,
            kernel=kernel,
            strategy=strat,
            scene=scene,
            cells=cells,
            steps=steps,
            warmup=args.warmup,
            bench_path=dest,
            pass_timers=pass_timers,
            adapter=args.adapter,
        )
        if rc != 0 or data is None:
          print(
              f"error: run failed for {tag} (pass_timers={pass_timers}):\n"
              f"{out}\n{err}",
              file=sys.stderr,
          )
          return 1

  repo_root = pathlib.Path(__file__).resolve().parents[2]
  manifest = {
      "schema_version": 1,
      "date": dt.datetime.now(dt.timezone.utc).isoformat(),
      "status_label": (
          "preliminary (pre-validation)" if args.preliminary else "validated"
      ),
      "git": git_info(repo_root),
      "os": {
          "system": platform.system(),
          "release": platform.release(),
          "machine": platform.machine(),
      },
      "power_mode": detect_power_mode(),
      "host_hash": host_hash(),
      "device_meta": device_meta,
      "binary": str(args.binary),
      "command": " ".join(sys.argv),
      "blocks": args.blocks,
      "seed": args.seed,
      "warmup_steps": args.warmup,
      "min_gpu_ms": args.min_gpu_ms,
      "steps_by_case": steps_by_case,
      "kernels": args.kernels,
      "supported_strategies": supported_strategies,
      "skipped_strategies": skipped_strategies,
      "block_orders": block_orders,
  }
  manifest_path = out_dir / "manifest.json"
  manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
  print(f"wrote {manifest_path}")
  return 0


if __name__ == "__main__":
  raise SystemExit(main())
