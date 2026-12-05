# Cross-check against the authors' CK-MPM Python demo

Spec §8 asks to compare our CK implementation with the authors' code on a
shared simple scene. This run compares **our CPU reference** (`CpuReference`,
which the GPU is checked against) with the authors' **Python/Taichi demo**,
for one substep and both kernels. Their CUDA code was not run (it needs CUDA).

- **Date:** 2026-12-05
- **Commit:** `feat/authors-crosscheck` on `dev` `a42402e`
- **Authors' code:** github.com/Simulation-Intelligence/CK-MPM at
  `548f76651e5317e1dea692677eefcacc9d2dea92`, file `python-src/python_demo.py`
  (sha256 `7f7cab07…2a47`, recorded in the fixture header), Apache-2.0, not
  vendored
- **Runtime:** Taichi 1.7.4 (LLVM 15, CPU backend, float64), NumPy 1.26.4,
  Python 3.12.12 in a venv; Linux 7.3.6-arch1-2
- **Fixture:** [`tests/data/authors_crosscheck.csv`](../../../tests/data/authors_crosscheck.csv)
  (1,024 rows); test output: [`test-output.txt`](test-output.txt)

```sh
uv venv --python 3.12 .venv && uv pip install --python .venv/bin/python taichi==1.7.4 numpy==1.26.4
git clone https://github.com/Simulation-Intelligence/CK-MPM.git
.venv/bin/python -I scripts/crosscheck/authors_python.py \
  --demo CK-MPM/python-src/python_demo.py --out tests/data/authors_crosscheck.csv
build/debug/ckmpm_tests -tc="authors*" -s
```

## What is compared

Their demo is PIC with fixed-corotated elasticity and an exact-kernel-gradient
F update; ours is MLS/APIC with neo-Hookean elasticity (`docs/methods/mpm-equations.md`
§8). One step from F = I and C = 0 removes both differences: both stresses
are zero at F = I and the APIC affine term is zero. What is left, and what this
checks, is the transfer itself: kernel weights (Q: quadratic B-spline; CK:
`1 − |u| + sin(2π|u|)/2π`), CK's two grids at ±dx/4, P2G of mass and momentum,
grid velocity and gravity, G2P with CK's average of the two grids, and
advection.

Scene: 256 particles uniformly at random in [0.45, 0.55]³ (8 per cell, the
particle mass both codes assume), 32³ cells, dx = 1/32, ρ = 1000,
gravity −4 m/s² (the demo's value; set on our side), dt = 1e-4, far from both
codes' walls. Two velocity fields: `affine` (v₀ + L(x − c), random L) and
`nonlinear` (affine plus 0.05 m/s sine terms).

The demo runs unmodified except for textual patches the script checks
(each must match): CPU arch and float64 instead of CUDA and float32, grid size
32, particle capacity, and the CK/Q switch.

## Results

| Case | Kernel | max \|Δx\| / dx | max \|Δv\| / max \|v\| | max \|ΔF\|_F | max \|F − I\|_F (theirs) | gap / update |
|---|---|---:|---:|---:|---:|---:|
| affine | CK | 0 | 5.5e-13 | 1.96e-5 | 1.80e-4 | 11 % |
| affine | Q | 8.9e-15 | 7.2e-12 | 9.59e-6 | 1.49e-4 | 6.4 % |
| nonlinear | CK | 0 | 4.7e-13 | 3.11e-5 | 3.48e-4 | 8.9 % |
| nonlinear | Q | 8.9e-15 | 6.3e-12 | 1.71e-5 | 2.64e-4 | 6.5 % |

- **Positions and velocities agree to float64 rounding** for both kernels and
  both fields (≤ 9e-15 dx, ≤ 7.3e-12 relative). So the CK weights, grid
  offsets, two-grid averaging and gravity are the same as the authors'.
- **F differs by 6–11 % of the F update.** This comes from the update formula,
  not the transfer: theirs is `F ← (I + dt Σᵢ vᵢ ⊗ ∇wᵢ) F` with the exact kernel
  gradient (with a ½ for the two CK grids); ours is `F ← (I + dt B D⁻¹) F`
  (MLS). Both reproduce an affine grid velocity field exactly, but the grid
  field made by P2G from scattered particles is not affine, so the two
  estimates of ∇v differ. The test bounds the gap at 50 % of the update.

## Not covered

- Non-zero stress (F ≠ I): the materials differ by design.
- More than one step: from step 2 our APIC C ≠ 0 and their PIC has no C.
- The authors' CUDA code (`include/mpm_algorithm.cuh`), which is what our
  MLS/APIC follows; it was compared by reading (`mpm-equations.md` §6.3, §8).
