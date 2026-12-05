#!/usr/bin/env python3
"""Unit tests for cantilever.py (Python 3 + NumPy only)."""

from __future__ import annotations

import math
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

import cantilever  # noqa: E402

SCENE = cantilever.Beam(E=5e6, nu=0.3, rho=1000.0, g=9.81, length=0.5, height=0.125)


class BeamTheory(unittest.TestCase):
    def test_euler_bernoulli_matches_scenes_doc(self) -> None:
        # docs/methods/scenes.md: q = 153.28125 N/m, delta = 0.011772 m.
        self.assertAlmostEqual(SCENE.load, 153.28125, places=9)
        self.assertAlmostEqual(SCENE.euler_bernoulli(), 0.011772, places=6)

    def test_timoshenko_adds_a_few_percent_for_a_stubby_beam(self) -> None:
        ratio = SCENE.timoshenko() / SCENE.euler_bernoulli()
        self.assertGreater(ratio, 1.03)
        self.assertLess(ratio, 1.10)

    def test_first_frequency(self) -> None:
        # (1.8751^2 / (2 pi L^2)) sqrt(E h^2 / (12 rho)) = 5.7113 Hz.
        self.assertAlmostEqual(SCENE.first_frequency(), 5.7113, places=3)


class Analyse(unittest.TestCase):
    def test_damped_cosine_released_from_rest(self) -> None:
        # dy = -d (1 - e^{-a t} cos(w t)): starts at 0 at rest, mean -d.
        d, f, a = 0.012, 5.0, 0.3
        t = np.linspace(0.0, 2.0, 4001)
        dy = -d * (1.0 - np.exp(-a * t) * np.cos(2.0 * math.pi * f * t))
        o = cantilever.analyse(t, dy)
        self.assertAlmostEqual(o.mean, -d, delta=2e-4)
        self.assertAlmostEqual(o.frequency, f, delta=0.02)
        self.assertGreaterEqual(o.periods, 8)
        self.assertLess(o.last_amplitude, o.first_amplitude)

    def test_no_oscillation_reports_nan_frequency(self) -> None:
        t = np.linspace(0.0, 1.0, 11)
        o = cantilever.analyse(t, -0.01 * t)
        self.assertTrue(math.isnan(o.frequency))
        self.assertEqual(o.periods, 0)

    def test_report_reads_a_trace(self) -> None:
        t = np.linspace(0.0, 1.0, 2001)
        dy = -0.0118 * (1.0 - np.cos(2.0 * math.pi * 5.7 * t))
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "q-32.csv"
            with path.open("w") as f:
                f.write("step,time_s,tip_dy_m\n")
                for i, (ti, yi) in enumerate(zip(t, dy)):
                    f.write(f"{i},{ti},{yi}\n")
            text = cantilever.report([path], SCENE)
        self.assertIn("`q-32`", text)
        self.assertIn("11.8", text)


if __name__ == "__main__":
    unittest.main()
