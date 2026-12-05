# GPU vs CPU Reference Validation (2026-12-05)

## Environment

- **Date:** 2026-12-05
- **Base commit:** `a53385f` (`feat/mpm-gpu`, with lane-i integration fixes applied)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2)
- **Driver:** Intel open-source Mesa driver Mesa 26.3.1-arch1.3 (Vulkan 1.4.363)
- **OS:** Linux 7.3.6-arch1-2 x86_64
- **Build:** `debug` preset (GCC 16.2.1, Vulkan validation + synchronization validation enabled; 0 validation errors on all runs)
- **Scene:** `block` (`cells = 32`, `ppc = 8`, `N = 6480` particles, `L = 1.0 m`, `E = 1e5 Pa`, `nu = 0.3`, `rho = 1000 kg/m^3`, `g = (0, -9.81, 0) m/s^2`, `cfl = 0.3`, `dt = 8.08023e-4 s`). Note: `jelly` is not yet present on this branch (`make_scene` defines only `block`).

## Commands

```sh
./build/debug/ckmpm --run --kernel q --steps 2000 --check-every 50
./build/debug/ckmpm --run --kernel ck --steps 2000 --check-every 50
./build/debug/ckmpm --selftest
```

GPU energy curves were sampled from `.ckps` v2 snapshots dumped by `./build/debug/ckmpm --run --kernel q|ck --steps <S> --no-pass-timers --dump <file>` for `S = 50, 100, ..., 2000` and paired with double-precision `CpuReference` energies computed with `energies()` (`src/sim/metrics.cpp`).

## Raw Data

- [`block_q_gpu_vs_cpu.csv`](block_q_gpu_vs_cpu.csv): 40 checkpoints (steps 50–2000) of GPU vs CPU error metrics for Q.
- [`block_ck_gpu_vs_cpu.csv`](block_ck_gpu_vs_cpu.csv): 40 checkpoints (steps 50–2000) of GPU vs CPU error metrics for CK.
- [`block_q_energies.csv`](block_q_energies.csv): GPU and CPU mechanical energies (`kinetic`, `elastic`, `gravitational`, `total`), vertical extent, and `min det F` every 50 steps for Q.
- [`block_ck_energies.csv`](block_ck_energies.csv): same for CK.

## Summary: First-Violation Table (Spec §8 Tolerances)

Spec §8 tolerances: `pos_rmse_norm <= 1e-3`, `vel_rel_l2 <= 1e-2`, `F_rel_fro <= 1e-2`, `finite == true`, `min_det_F > 0`.

| Kernel | Steps | Checkpoints | First Violation | Peak `pos_rmse_norm` | Peak `vel_rel_l2` | Peak `F_rel_fro` | Final `min_det_F` | Clamps (2000 steps) | Validation Errors |
|---|---:|---:|---|---:|---:|---:|---:|---:|---:|
| `q` | 2000 | 40 (every 50) | **none** | `5.798e-05` (step 2000) | `8.777e-04` (step 1900) | `3.925e-04` (step 2000) | `0.9707` | `0` | `0` |
| `ck` | 2000 | 40 (every 50) | **none** | `1.224e-05` (step 2000) | `6.077e-04` (step 1850) | `9.495e-05` (step 2000) | `0.5597` | `0` | `0` |

## Energy Curves Summary (0–2000 steps, `E_0 = 159.138 J`)

Both kernels exhibit **strictly monotonically decreasing** total mechanical energy across every 50-step interval on both GPU and CPU (no energy growth). GPU and CPU total energies agree within `<= 0.0013 J` (`< 0.001 %`) over the entire 2000-step trajectory.

| Kernel | `E_tot(0)` (J) | `E_tot(400)` (J) | `E_tot(700)` (J) | `E_tot(1300)` (J) | `E_tot(2000)` (J) | Max `|E_gpu - E_cpu|` (J) | Max 50-step `ΔE_gpu` (J) |
|---|---:|---:|---:|---:|---:|---:|---:|
| `q` (GPU) | `159.138` | `150.564` | `142.424` | `120.302` | `106.723` | `0.000529` | `-0.038709` |
| `ck` (GPU) | `159.138` | `150.700` | `139.088` | `117.411` | `100.284` | `0.001298` | `-0.010070` |

## Key Findings (Items 4a & 4b)

1. **Slip wall and safety clamp (4a):** Prior to the fix, strict `x_i < wall_lo` left Q's wall-plane node `j = 3` unconstrained while the G2P clamp sat at `[wall_lo, wall_hi]`, acting as a second, non-variational particle-level wall (`174,798` clamps on Q, `1,730` on CK over 2000 steps) and causing `E_tot(2000)` on Q to drop to `60.95 J` (and GPU vs CPU to fail at step 400 because `cpu_reference.cpp` also omitted velocity zeroing on clamp). Switching to inclusive slip walls (`x_i <= wall_lo + 1e-4*dx`, `x_i >= wall_hi - 1e-4*dx`), moving the G2P safety clamp to `[dx, L - dx]`, and zeroing `v_new[a]` on clamp in `cpu_reference.cpp` eliminated all contact clamps (`0` clamps on both kernels) and brought both Q and CK well inside spec tolerances for all 2000 steps.
2. **CK height extent `1.49x` and `min det F = 0.56` at step 2000 (4b):** Verified as genuine rigid-body tumbling plus corner-first floor impact, not instability. Total energy strictly decreases (`159.14 -> 100.28 J`), particle cloud RMS radius stays constant (`0.146 m`, intact cube), and angular momentum is conserved in flight (`L ≈ (0.91, 0, -0.91)` between steps 1800 and 1900). Because CK's two staggered grids are offset along the `(1, 1, 1)` body diagonal (`±dx/4`), each floor impact breaks axis-reflection symmetry while preserving `x <-> z` symmetry, inducing a gradual tilt around `(1, 0, -1)`. By step 1950–2000 the cube is rotated ~45–55° (so its vertical extent approaches its face/body diagonal, `1.49–1.62x`) and its lowest corner hits the floor first, locally compressing that corner to `min det F = 0.560` while 95%+ of particles remain near `det F ≈ 1.0`.
