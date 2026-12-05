# Validity: grid mass error, det F and finiteness (spec section 8)

Spec target: relative mass error <= 1e-4, no NaN/Inf, det F > 0.

- **Date:** 2026-12-05
- **Code:** `2aec645` (`feat/impact-scenes`; runs used the same code before clang-format) (adds the
  `grid_mass_rel_err` trace column)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3 (ANV,
  Vulkan 1.4.363), Linux 7.3.6-arch1-2; release build
- **Coverage:** 96 runs = 8 scenes x 2 kernels x 2 strategies (G-link,
  G-coop) x 3 grids (32^3, 64^3, 128^3), 200 steps each, sampled every 50
  steps (up to 262,144 particles)
- **Raw data:** [`traces/`](traces/); per-run table: [`summary.md`](summary.md)

```sh
for c in 32 64 128; do
  for s in block jelly cantilever cantilever-small uniform clustered jelly-wall jelly-collide; do
    for k in q ck; do for st in glink gcoop; do
      ./build/release/ckmpm --run --scene $s --kernel $k --strategy $st --cells $c \
        --steps 200 --no-pass-timers --trace traces/$s-$k-$st-$c.csv --trace-every 50
    done; done
  done
done
```

**Mass error** is `grid_mass_rel_err`: after a step, the FP32 node masses of
each grid are summed (in FP64 on the host) and compared with the particle
mass; the worst grid is reported. Particle masses themselves never change, so
this measures what P2G loses or gains in FP32 accumulation.

## Results

| | Max mass error | Where |
|---|---:|---|
| all 96 runs | **1.43e-6** | `clustered`, Q, G-link, 64^3 |
| G-link, Q / CK | 1.43e-6 / 7.0e-7 | |
| G-coop, Q / CK | 2.9e-8 / 4.1e-8 | |
| median per grid size | 1.8e-8 (32^3), 1.6e-8 (64^3), 2.2e-8 (128^3) | |

- **Mass error: met**, 70x below the 1e-4 limit in the worst case. It is
  largest where many particles add into the same node (`clustered`, 64
  particles per cell) with G-link, which sums a node's contributions one after
  another; G-coop's tree reduction keeps it near 3e-8.
- **Validity: met.** Every sampled state is finite and the smallest det F
  over all runs is 0.626 (32^3), 0.713 (64^3), 0.940 (128^3) (> 0).
