#!/usr/bin/env python3
"""One-step cross-check fixture from the CK-MPM authors' Python demo.

Runs `python-src/python_demo.py` of github.com/Simulation-Intelligence/CK-MPM
(Apache-2.0; not vendored here) for one substep, for CK and Q, from identical
particle states, and writes the result as a CSV fixture that
`tests/test_authors_crosscheck.cpp` compares with our CPU reference.

Why one step from F = I, C = 0: the demo is PIC with fixed-corotated
elasticity and an exact-gradient F update; ours is APIC/MLS with neo-Hookean
elasticity. At F = I both stresses are zero and with C = 0 the affine term
vanishes, so the first step's P2G, grid update and G2P go through the same
equations in both codes (weights, staggered CK grids, grid averaging,
gravity). Velocity cases:

- `affine`: v = v0 + L (x - c);
- `nonlinear`: affine + sine terms.

x and v must agree to rounding in both. F does not have to: the demo's F
update uses the exact kernel gradient, ours B D^-1 (MLS). Both reproduce an
affine grid velocity field exactly, but the grid field P2G makes from
scattered particles is not affine, so the two differ; the test bounds the gap
relative to the size of the F update.

The demo is run unmodified except for these textual patches (each must match
exactly once, else the script stops): CPU arch and float64 instead of CUDA
and float32, the grid size, the particle capacity, and the CK/Q switch.
Particles sit far from both codes' walls.

Usage (needs `taichi==1.7.4`, `numpy`; Python <= 3.12):
  authors_python.py --demo CK-MPM/python-src/python_demo.py \
      --out tests/data/authors_crosscheck.csv
"""

from __future__ import annotations

import argparse
import hashlib
import importlib.util
import subprocess
import sys
import tempfile
from pathlib import Path

import numpy as np

CASES = ("affine", "nonlinear")
KERNELS = ("ck", "q")
GRAVITY_Y = -4.0  # the demo's `gravity`; the C++ test sets ours to match
PPC = 8  # the demo's particle_volume = dx^3 / 8
RHO = 1000.0


def patches(cells: int, particles: int, kernel: str) -> list[tuple[str, str]]:
    return [
        (
            "ti.init(arch=ti.cuda, default_fp = ti.f32, device_memory_GB=16, "
            "debug=False, kernel_profiler=True, fast_math=False)",
            "ti.init(arch=ti.cpu, default_fp=ti.f64, debug=False, fast_math=False)",
        ),
        ("n_grid = 256", f"n_grid = {cells}"),
        ("n_max_particles = 2000000", f"n_max_particles = {particles}"),
        ("mpm_float = ti.float32", "mpm_float = ti.float64"),
        ("dt: ti.f32", "dt: ti.f64"),
        ("-> ti.f32:", "-> ti.f64:"),
        ("use_ckmpm = True", f"use_ckmpm = {kernel == 'ck'}"),
    ]


def patched_source(demo: Path, cells: int, particles: int, kernel: str) -> str:
    src = demo.read_text()
    for old, new in patches(cells, particles, kernel):
        count = src.count(old)
        if old == "-> ti.f32:":
            if count < 1:
                raise SystemExit(f"patch target not found: {old!r}")
            src = src.replace(old, new)
            continue
        if count != 1:
            raise SystemExit(f"patch target {old!r} found {count} times, expected 1")
        src = src.replace(old, new)
    return src


def initial_states(particles: int, seed: int) -> dict[str, tuple[np.ndarray, np.ndarray]]:
    rng = np.random.default_rng(seed)
    # A 0.1 m cube: 3.2^3 cells at 32^3, so 256 particles is the 8 per cell
    # the simulator assumes (particle mass rho dx^3 / 8).
    x = rng.uniform(0.45, 0.55, size=(particles, 3))
    c = np.full(3, 0.5)
    v0 = np.array([0.3, -0.2, 0.1])
    L = rng.uniform(-1.0, 1.0, size=(3, 3))
    affine = v0 + (x - c) @ L.T
    k = 2.0 * np.pi / 0.2
    wiggle = 0.05 * np.stack(
        [np.sin(k * x[:, 1]), np.sin(k * x[:, 2]), np.sin(k * x[:, 0])], axis=1
    )
    return {"affine": (x, affine), "nonlinear": (x, affine + wiggle)}


def worker(args: argparse.Namespace) -> int:
    """Run one kernel in this process (the demo fixes the grid shape at import)."""
    src = patched_source(args.demo, args.cells, args.particles, args.kernel)
    mod_path = args.workdir / f"demo_{args.kernel}.py"
    mod_path.write_text(src)
    spec = importlib.util.spec_from_file_location(f"demo_{args.kernel}", mod_path)
    assert spec is not None and spec.loader is not None
    demo = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(demo)

    method = 0 if args.kernel == "ck" else 1
    out = {}
    for case, (x, v) in initial_states(args.particles, args.seed).items():
        demo.mass_grid_root.deactivate_all()
        demo.momentum_grid_root.deactivate_all()
        demo.particle_position.from_numpy(x)
        demo.particle_velocity.from_numpy(v)
        demo.particle_F.from_numpy(np.tile(np.eye(3), (args.particles, 1, 1)))
        demo.substep(method, 1, args.dt, args.particles)
        out[f"{case}_x"] = demo.particle_position.to_numpy()
        out[f"{case}_v"] = demo.particle_velocity.to_numpy()
        out[f"{case}_F"] = demo.particle_F.to_numpy()
    np.savez(args.workdir / f"{args.kernel}.npz", **out)
    return 0


def main(argv: list[str]) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--demo", type=Path, required=True)
    ap.add_argument("--out", type=Path)
    ap.add_argument("--cells", type=int, default=32)
    ap.add_argument("--particles", type=int, default=256)
    ap.add_argument("--dt", type=float, default=1e-4)
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--kernel", choices=KERNELS, help=argparse.SUPPRESS)
    ap.add_argument("--workdir", type=Path, help=argparse.SUPPRESS)
    args = ap.parse_args(argv)
    if args.kernel:
        return worker(args)
    if args.out is None:
        ap.error("--out is required")

    with tempfile.TemporaryDirectory() as tmp:
        for kernel in KERNELS:
            subprocess.run(
                [sys.executable, "-I", __file__, *argv, "--kernel", kernel,
                 "--workdir", tmp],
                check=True,
            )
        results = {k: np.load(Path(tmp) / f"{k}.npz") for k in KERNELS}

    sha = hashlib.sha256(args.demo.read_bytes()).hexdigest()
    states = initial_states(args.particles, args.seed)
    cols = (
        ["case", "kernel", "p"]
        + [f"x0_{a}" for a in "xyz"] + [f"v0_{a}" for a in "xyz"]
        + [f"x1_{a}" for a in "xyz"] + [f"v1_{a}" for a in "xyz"]
        + [f"F1_{r}{c}" for r in range(3) for c in range(3)]
    )
    with args.out.open("w") as f:
        f.write(
            f"# cells={args.cells} dt={args.dt!r} gravity_y={GRAVITY_Y!r} "
            f"ppc={PPC} rho={RHO!r} particles={args.particles} seed={args.seed} "
            f"demo_sha256={sha}\n"
        )
        f.write(",".join(cols) + "\n")
        for case in CASES:
            x0, v0 = states[case]
            for kernel in KERNELS:
                r = results[kernel]
                x1, v1, F1 = r[f"{case}_x"], r[f"{case}_v"], r[f"{case}_F"]
                for p in range(args.particles):
                    vals = [*x0[p], *v0[p], *x1[p], *v1[p], *F1[p].reshape(9)]
                    f.write(f"{case},{kernel},{p}," + ",".join(f"{v:.17g}" for v in vals) + "\n")
    print(f"wrote {args.out} ({len(CASES) * len(KERNELS) * args.particles} rows)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
