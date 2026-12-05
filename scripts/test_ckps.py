#!/usr/bin/env python3
"""Unit tests for ckps.py and compare_snapshots.py (Python 3 + NumPy only)."""

from __future__ import annotations

import os
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

import numpy as np

SCRIPTS_DIR = Path(__file__).resolve().parent
sys.path.insert(0, str(SCRIPTS_DIR))

import ckps  # noqa: E402
import compare_snapshots  # noqa: E402

HEADER_FMT = "<8sQQdIIIIdd"
assert struct.calcsize(HEADER_FMT) == 64


def write_v2_ckps(
    path: Path,
    *,
    x: np.ndarray,
    v: np.ndarray,
    F: np.ndarray,
    C: np.ndarray,
    step: int = 0,
    time: float = 0.0,
    kernel: int = 0,
    cells: int = 32,
    ppc: int = 8,
    domain: float = 1.0,
    dt: float = 1e-4,
    magic: bytes = b"CKPS\x00\x00\x00\x02",
    reserved: int = 0,
) -> None:
    n = int(x.shape[0])
    header = struct.pack(
        HEADER_FMT,
        magic,
        n,
        step,
        float(time),
        kernel,
        cells,
        ppc,
        reserved,
        float(domain),
        float(dt),
    )
    x_arr = np.asarray(x, dtype="<f8").reshape(n, 3)
    v_arr = np.asarray(v, dtype="<f8").reshape(n, 3)
    # Row-major (n, 3, 3) -> column-major on disk.
    f_arr = np.asarray(F, dtype="<f8").reshape(n, 3, 3).transpose(0, 2, 1)
    c_arr = np.asarray(C, dtype="<f8").reshape(n, 3, 3).transpose(0, 2, 1)
    with open(path, "wb") as f:
        f.write(header)
        f.write(np.ascontiguousarray(x_arr).tobytes())
        f.write(np.ascontiguousarray(v_arr).tobytes())
        f.write(np.ascontiguousarray(f_arr).tobytes())
        f.write(np.ascontiguousarray(c_arr).tobytes())


class TestCkps(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def _sample_arrays(self, n: int = 3):
        rng = np.random.default_rng(12345)
        x = rng.uniform(0.1, 0.9, size=(n, 3))
        v = rng.normal(0.0, 1.5, size=(n, 3))
        # Deliberately asymmetric matrices to verify column-major transpose.
        F = np.broadcast_to(np.eye(3), (n, 3, 3)).copy()
        F[:, 0, 1] = np.arange(1, n + 1) * 0.125
        F[:, 2, 0] = -np.arange(1, n + 1) * 0.05
        C = rng.normal(0.0, 2.0, size=(n, 3, 3))
        return x, v, F, C

    def test_roundtrip_q_and_ck(self) -> None:
        x, v, F, C = self._sample_arrays(4)
        for code, name in ((0, "q"), (1, "ck")):
            p = self.dir / f"snap_{name}.ckps"
            write_v2_ckps(
                p,
                x=x,
                v=v,
                F=F,
                C=C,
                step=42,
                time=0.042,
                kernel=code,
                cells=48,
                ppc=27,
                domain=1.5,
                dt=2.5e-4,
            )
            got = ckps.load(p)
            self.assertEqual(
                set(got.keys()),
                {
                    "x",
                    "v",
                    "F",
                    "C",
                    "step",
                    "time",
                    "kernel",
                    "cells",
                    "ppc",
                    "domain",
                    "dt",
                },
            )
            self.assertEqual(got["step"], 42)
            self.assertAlmostEqual(got["time"], 0.042, places=15)
            self.assertEqual(got["kernel"], name)
            self.assertEqual(got["cells"], 48)
            self.assertEqual(got["ppc"], 27)
            self.assertEqual(got["domain"], 1.5)
            self.assertEqual(got["dt"], 2.5e-4)
            np.testing.assert_array_equal(got["x"], x)
            np.testing.assert_array_equal(got["v"], v)
            np.testing.assert_array_equal(got["F"], F)
            np.testing.assert_array_equal(got["C"], C)

    def test_empty_snapshot(self) -> None:
        p = self.dir / "empty.ckps"
        empty3 = np.zeros((0, 3), dtype="<f8")
        empty33 = np.zeros((0, 3, 3), dtype="<f8")
        write_v2_ckps(p, x=empty3, v=empty3, F=empty33, C=empty33)
        got = ckps.load(p)
        self.assertEqual(got["x"].shape, (0, 3))
        self.assertEqual(got["v"].shape, (0, 3))
        self.assertEqual(got["F"].shape, (0, 3, 3))
        self.assertEqual(got["C"].shape, (0, 3, 3))

    def test_rejects_other_versions_and_bad_files(self) -> None:
        x, v, F, C = self._sample_arrays(2)

        for bad_magic in (b"CKPS\x00\x00\x00\x01", b"CKPS\x00\x00\x00\x03", b"XXXX\x00\x00\x00\x02"):
            p = self.dir / "bad_magic.ckps"
            write_v2_ckps(p, x=x, v=v, F=F, C=C, magic=bad_magic)
            with self.assertRaises(ValueError):
                ckps.load(p)

        p_kern = self.dir / "bad_kern.ckps"
        write_v2_ckps(p_kern, x=x, v=v, F=F, C=C, kernel=2)
        with self.assertRaises(ValueError):
            ckps.load(p_kern)

        p_trunc = self.dir / "trunc.ckps"
        write_v2_ckps(p_trunc, x=x, v=v, F=F, C=C)
        raw = p_trunc.read_bytes()
        p_trunc.write_bytes(raw[:40])
        with self.assertRaises(ValueError):
            ckps.load(p_trunc)

        p_short = self.dir / "short_payload.ckps"
        p_short.write_bytes(raw[:-8])
        with self.assertRaises(ValueError):
            ckps.load(p_short)

        p_long = self.dir / "long_payload.ckps"
        p_long.write_bytes(raw + b"\x00" * 8)
        with self.assertRaises(ValueError):
            ckps.load(p_long)


class TestCompareSnapshots(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.dir = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def _run_cli(self, test_path: Path, ref_path: Path) -> subprocess.CompletedProcess[str]:
        return subprocess.run(
            [sys.executable, str(SCRIPTS_DIR / "compare_snapshots.py"), str(test_path), str(ref_path)],
            capture_output=True,
            text=True,
            check=False,
        )

    def test_identical_and_metrics_and_floor(self) -> None:
        n = 5
        x = np.linspace(0.2, 0.8, n * 3).reshape(n, 3)
        v = np.zeros((n, 3))
        F = np.broadcast_to(np.eye(3), (n, 3, 3)).copy()
        C = np.zeros((n, 3, 3))
        ref_p = self.dir / "ref.ckps"
        test_p = self.dir / "test.ckps"
        write_v2_ckps(ref_p, x=x, v=v, F=F, C=C, dt=1e-4, domain=2.0)
        write_v2_ckps(test_p, x=x, v=v, F=F, C=C, dt=1e-4, domain=2.0)

        res = self._run_cli(test_p, ref_p)
        self.assertEqual(res.returncode, 0, res.stderr)

        # Tiny velocity perturbation at rest stays inside floor |g|*dt = 9.81e-4.
        v_small = np.full((n, 3), 1e-7)
        write_v2_ckps(test_p, x=x, v=v_small, F=F, C=C, dt=1e-4, domain=2.0)
        metrics = compare_snapshots.compare(ckps.load(test_p), ckps.load(ref_p))
        self.assertEqual(metrics["pos_rmse_norm"], 0.0)
        self.assertLess(metrics["vel_rel_l2"], 1e-2)
        self.assertEqual(metrics["F_rel_fro"], 0.0)
        res = self._run_cli(test_p, ref_p)
        self.assertEqual(res.returncode, 0, res.stderr)

        # Position shift > 1e-3 * domain fails with exit code 1.
        x_bad = x.copy()
        x_bad[:, 0] += 3e-3  # 3e-3 / 2.0 = 1.5e-3 > 1e-3
        write_v2_ckps(test_p, x=x_bad, v=v, F=F, C=C, dt=1e-4, domain=2.0)
        res_bad = self._run_cli(test_p, ref_p)
        self.assertEqual(res_bad.returncode, 1)

    def test_mismatch_refusal(self) -> None:
        n = 3
        x = np.full((n, 3), 0.5)
        v = np.zeros((n, 3))
        F = np.broadcast_to(np.eye(3), (n, 3, 3)).copy()
        C = np.zeros((n, 3, 3))
        ref_p = self.dir / "ref.ckps"
        write_v2_ckps(ref_p, x=x, v=v, F=F, C=C, kernel=0, cells=32, ppc=8, domain=1.0, dt=1e-4)

        cases = [
            ("kernel", {"kernel": 1}),
            ("cells", {"cells": 64}),
            ("ppc", {"ppc": 27}),
            ("domain", {"domain": 2.0}),
            ("dt", {"dt": 2e-4}),
        ]
        for label, overrides in cases:
            bad_p = self.dir / f"bad_{label}.ckps"
            kwargs = dict(x=x, v=v, F=F, C=C, kernel=0, cells=32, ppc=8, domain=1.0, dt=1e-4)
            kwargs.update(overrides)
            write_v2_ckps(bad_p, **kwargs)
            res = self._run_cli(bad_p, ref_p)
            self.assertNotEqual(res.returncode, 0, f"expected refusal for {label}")
            self.assertIn(label, res.stderr.lower())

        # Count mismatch
        bad_count = self.dir / "bad_count.ckps"
        write_v2_ckps(
            bad_count,
            x=x[:2],
            v=v[:2],
            F=F[:2],
            C=C[:2],
            kernel=0,
            cells=32,
            ppc=8,
            domain=1.0,
            dt=1e-4,
        )
        res_count = self._run_cli(bad_count, ref_p)
        self.assertNotEqual(res_count.returncode, 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
