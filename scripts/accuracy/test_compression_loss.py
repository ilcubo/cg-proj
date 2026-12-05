#!/usr/bin/env python3
"""Unit tests for compression_loss.py (Python 3 + NumPy only)."""

from __future__ import annotations

import sys
import unittest
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))

import compression_loss  # noqa: E402


class Analyse(unittest.TestCase):
    def test_first_kinetic_minimum_after_the_impact(self) -> None:
        t = np.arange(8.0)
        k = np.array([10.0, 10.0, 8.0, 3.0, 1.0, 2.0, 6.0, 0.5])
        e = np.array([10.0, 10.0, 9.9, 9.8, 9.5, 9.4, 9.2, 9.0])
        c = compression_loss.analyse(t, e, k)
        self.assertEqual(c.impact_time, 2.0)
        self.assertEqual(c.max_time, 4.0)  # not the later dip at t = 7
        self.assertAlmostEqual(c.kinetic_left, 0.1)
        self.assertAlmostEqual(c.loss_at_max, 0.05)
        self.assertAlmostEqual(c.loss_at_end, 0.1)

    def test_no_impact_raises(self) -> None:
        with self.assertRaises(ValueError):
            compression_loss.analyse(np.arange(3.0), np.ones(3), np.ones(3))


if __name__ == "__main__":
    unittest.main()
