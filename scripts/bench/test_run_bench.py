#!/usr/bin/env python3
"""Unit tests for run_bench.strategy_args (Python 3 only)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

import report  # noqa: E402
import run_bench  # noqa: E402


class StrategyArgs(unittest.TestCase):
  def test_plain_strategies(self) -> None:
    for label in ("glink", "gcser", "satom", "select"):
      self.assertEqual(run_bench.strategy_args(label), ["--strategy", label])
    # Plain `gcoop` pins W = 32 (ckmpm's CK default is 16).
    self.assertEqual(
        run_bench.strategy_args("gcoop"), ["--strategy", "gcoop", "--coop-width", "32"]
    )

  def test_fixed_point_labels(self) -> None:
    self.assertEqual(run_bench.strategy_args("satomfx"), ["--strategy", "satomfx"])
    self.assertEqual(
        run_bench.strategy_args("satomfx-direct"),
        ["--strategy", "satomfx", "--fx-no-subgroup"],
    )
    self.assertEqual(
        report.strategy_label({"strategy": "satomfx", "fx_subgroup": False}),
        "satomfx-direct",
    )
    self.assertEqual(
        report.strategy_label({"strategy": "satomfx", "fx_subgroup": True}), "satomfx"
    )

  def test_coop_width_labels(self) -> None:
    self.assertEqual(
        run_bench.strategy_args("gcoop16"),
        ["--strategy", "gcoop", "--coop-width", "16"],
    )
    self.assertEqual(run_bench.strategy_args("gcoop128")[-1], "128")

  def test_fused_labels(self) -> None:
    self.assertEqual(
        run_bench.strategy_args("glink+fused"),
        ["--strategy", "glink", "--fuse-grids"],
    )
    self.assertEqual(
        run_bench.strategy_args("gcoop16+fused"),
        ["--strategy", "gcoop", "--coop-width", "16", "--fuse-grids"],
    )

  def test_bad_labels(self) -> None:
    for label in ("gcoop24", "gcoopx", "fast", "glink+fused+fused", "+fused"):
      with self.assertRaises(ValueError):
        run_bench.strategy_args(label)


class StrategyLabel(unittest.TestCase):
  def test_report_labels_match_run_bench(self) -> None:
    self.assertEqual(report.strategy_label({"strategy": "gcoop", "coop_width": 16}), "gcoop16")
    self.assertEqual(report.strategy_label({"strategy": "gcoop", "coop_width": 32}), "gcoop")
    self.assertEqual(report.strategy_label({"strategy": "gcoop"}), "gcoop")
    self.assertEqual(report.strategy_label({"strategy": "gcser", "coop_width": 32}), "gcser")
    self.assertEqual(
        report.strategy_label(
            {"strategy": "gcoop", "coop_width": 16, "selection": {"gpu_ms": 1.0}}
        ),
        "select",
    )
    self.assertEqual(
        report.strategy_label({"strategy": "glink", "selection": None}), "glink"
    )
    self.assertEqual(
        report.strategy_label({"strategy": "glink", "fuse_grids": True}),
        "glink+fused",
    )
    self.assertEqual(
        report.strategy_label(
            {"strategy": "gcoop", "coop_width": 16, "fuse_grids": True}
        ),
        "gcoop16+fused",
    )
    self.assertEqual(
        report.strategy_label({"strategy": "glink", "fuse_grids": False}), "glink"
    )
    for label in report.STRATEGY_ORDER:
      run_bench.strategy_args(label)  # every reported label is runnable


if __name__ == "__main__":
  unittest.main()
