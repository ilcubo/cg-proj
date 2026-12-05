#!/usr/bin/env python3
"""Unit tests for energy_split.py (Python 3 + NumPy only)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

import energy_split  # noqa: E402


class Split(unittest.TestCase):
    def test_losses_go_to_the_phase_they_happen_in(self) -> None:
        t = np.array([0.0, 1.0, 2.0, 3.0, 4.0])
        e = np.array([100.0, 99.0, 90.0, 89.0, 88.0])
        # flight, contact (gap dips at t=2), contact, flight
        gap = np.array([1.0, 1.0, 0.0, 1.0, 1.0])
        s = energy_split.split(t, e, gap, threshold=0.5)
        self.assertAlmostEqual(s.total_loss, 12.0)
        self.assertAlmostEqual(s.flight_loss, 2.0)
        self.assertAlmostEqual(s.contact_loss, 10.0)
        self.assertAlmostEqual(s.flight_time, 2.0)
        self.assertAlmostEqual(s.contact_time, 2.0)
        self.assertAlmostEqual(s.flight_rate, 1.0)
        self.assertEqual(s.max_gain, 0.0)

    def test_gain_is_reported(self) -> None:
        t = np.array([0.0, 1.0, 2.0])
        e = np.array([10.0, 10.5, 9.0])
        s = energy_split.split(t, e, np.ones(3), threshold=0.5)
        self.assertAlmostEqual(s.max_gain, 0.5)

    def test_no_flight_gives_nan_rate(self) -> None:
        t = np.array([0.0, 1.0])
        s = energy_split.split(t, np.array([5.0, 4.0]), np.zeros(2), 0.5)
        self.assertTrue(np.isnan(s.flight_rate))
        self.assertAlmostEqual(s.contact_loss, 1.0)

    def test_first_impact_spans_the_first_contact_episode(self) -> None:
        t = np.arange(7.0)
        e = np.array([50.0, 50.0, 48.0, 45.0, 44.0, 44.0, 40.0])
        ke = np.array([0.0, 10.0, 12.0, 8.0, 6.0, 6.0, 1.0])
        gap = np.array([1.0, 1.0, 0.0, 0.0, 1.0, 1.0, 0.0])
        imp = energy_split.first_impact(t, e, ke, gap, 0.5)
        assert imp is not None
        self.assertEqual((imp.start, imp.end), (1.0, 4.0))
        self.assertAlmostEqual(imp.kinetic_in, 10.0)
        self.assertAlmostEqual(imp.loss, 6.0)
        self.assertIsNone(energy_split.first_impact(t, e, ke, np.ones(7), 0.5))

    def test_kernel_from_stem(self) -> None:
        self.assertEqual(energy_split.kernel_of(Path("jelly-ck.csv")), "ck")
        self.assertEqual(energy_split.kernel_of(Path("block-q.csv")), "q")
        self.assertEqual(energy_split.kernel_of(Path("block-ck-64.csv")), "ck")
        with self.assertRaises(ValueError):
            energy_split.kernel_of(Path("jelly.csv"))


if __name__ == "__main__":
    unittest.main()
