#!/usr/bin/env python3
"""Compare two .ckps v2 snapshots against spec section 8 tolerances."""

from __future__ import annotations

import argparse
import math
import sys
from pathlib import Path
from typing import Any

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ckps  # noqa: E402

DEFAULT_GRAVITY = 9.81
TOL_POS = 1e-3
TOL_VEL = 1e-2
TOL_F = 1e-2


def config_mismatch(test: dict[str, Any], ref: dict[str, Any]) -> str | None:
    """Return the first configuration mismatch between two snapshots, or None."""
    if test["kernel"] != ref["kernel"]:
        return f"kernel differs (test {test['kernel']}, ref {ref['kernel']})"
    if test["cells"] != ref["cells"]:
        return f"cells differ (test {test['cells']}, ref {ref['cells']})"
    if test["ppc"] != ref["ppc"]:
        return f"ppc differs (test {test['ppc']}, ref {ref['ppc']})"
    if test["domain"] != ref["domain"]:
        return f"domain differs (test {test['domain']} m, ref {ref['domain']} m)"
    if test["dt"] != ref["dt"]:
        return f"dt differs (test {test['dt']:.9g} s, ref {ref['dt']:.9g} s)"
    if test["x"].shape[0] != ref["x"].shape[0]:
        return (
            f"particle count differs (test {test['x'].shape[0]}, "
            f"ref {ref['x'].shape[0]})"
        )
    return None


def compare(
    test: dict[str, Any], ref: dict[str, Any], gravity: float = DEFAULT_GRAVITY
) -> dict[str, Any]:
    """Compute spec section 8 error metrics (matching src/sim/metrics.cpp)."""
    mismatch = config_mismatch(test, ref)
    if mismatch is not None:
        raise ValueError(mismatch)

    n = int(ref["x"].shape[0])
    if n == 0:
        return {
            "pos_rmse_norm": 0.0,
            "vel_rel_l2": 0.0,
            "F_rel_fro": 0.0,
            "finite": True,
            "min_det_F": math.inf,
        }

    dx = test["x"] - ref["x"]
    pos_rmse_norm = float(math.sqrt(float(np.mean(np.sum(dx * dx, axis=1)))) / ref["domain"])

    dv = test["v"] - ref["v"]
    dv_norm = float(math.sqrt(float(np.sum(dv * dv))))
    v_ref_norm = float(math.sqrt(float(np.sum(ref["v"] * ref["v"]))))
    v_scale = abs(float(gravity)) * float(ref["dt"])
    vel_denom = max(v_ref_norm, v_scale * math.sqrt(n))
    if vel_denom > 0.0:
        vel_rel_l2 = dv_norm / vel_denom
    else:
        vel_rel_l2 = math.inf if dv_norm > 0.0 else 0.0

    dF = test["F"] - ref["F"]
    dF2 = float(np.sum(dF * dF))
    F_ref2 = float(np.sum(ref["F"] * ref["F"]))
    if F_ref2 > 0.0:
        F_rel_fro = math.sqrt(dF2 / F_ref2)
    else:
        F_rel_fro = math.inf if dF2 > 0.0 else 0.0

    finite = bool(
        np.all(np.isfinite(test["x"]))
        and np.all(np.isfinite(test["v"]))
        and np.all(np.isfinite(test["F"]))
        and np.all(np.isfinite(test["C"]))
    )
    dets = np.linalg.det(test["F"])
    finite_dets = dets[np.isfinite(dets)]
    min_det_F = float(np.min(finite_dets)) if finite_dets.size > 0 else math.inf

    return {
        "pos_rmse_norm": pos_rmse_norm,
        "vel_rel_l2": vel_rel_l2,
        "F_rel_fro": F_rel_fro,
        "finite": finite,
        "min_det_F": min_det_F,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Compare two CK-MPM .ckps v2 snapshots."
    )
    parser.add_argument("test", help="Test snapshot (.ckps)")
    parser.add_argument("ref", help="Reference snapshot (.ckps)")
    parser.add_argument(
        "--gravity",
        type=float,
        default=DEFAULT_GRAVITY,
        help="Gravity magnitude |g| in m/s^2 for velocity floor (default: 9.81)",
    )
    parser.add_argument("--pos-tol", type=float, default=TOL_POS)
    parser.add_argument("--vel-tol", type=float, default=TOL_VEL)
    parser.add_argument("--F-tol", type=float, default=TOL_F)
    args = parser.parse_args(argv)

    try:
        test_snap = ckps.load(args.test)
        ref_snap = ckps.load(args.ref)
        mismatch = config_mismatch(test_snap, ref_snap)
        if mismatch is not None:
            print(f"error: configuration mismatch: {mismatch}", file=sys.stderr)
            return 2
        m = compare(test_snap, ref_snap, gravity=args.gravity)
    except ValueError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    ok = (
        math.isfinite(m["pos_rmse_norm"])
        and math.isfinite(m["vel_rel_l2"])
        and math.isfinite(m["F_rel_fro"])
        and m["pos_rmse_norm"] <= args.pos_tol
        and m["vel_rel_l2"] <= args.vel_tol
        and m["F_rel_fro"] <= args.F_tol
        and m["finite"]
        and m["min_det_F"] > 0.0
    )

    print(
        f"pos_rmse_norm={m['pos_rmse_norm']:.3e} (tol {args.pos_tol:.1e}) "
        f"vel_rel_l2={m['vel_rel_l2']:.3e} (tol {args.vel_tol:.1e}) "
        f"F_rel_fro={m['F_rel_fro']:.3e} (tol {args.F_tol:.1e}) "
        f"min_det_F={m['min_det_F']:.6f} finite={m['finite']}"
    )
    print("PASS" if ok else "FAIL")
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
