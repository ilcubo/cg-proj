# GPU vs CPU reference on `jelly` (both kernels)

Second scene for the spec §8 check, after `block`
([`../2026-12-05-gpu-vs-cpu/`](../2026-12-05-gpu-vs-cpu/)).

- **Date:** 2026-12-05
- **Commit:** `3a7936d` (`feat/accuracy`)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3 (ANV,
  Vulkan 1.4.363), Linux 7.3.6-arch1-2; release build; strategy G-link
- **Scene:** `jelly` at 32^3: 4,096 particles, elastic cube (side 0.25 m,
  `E = 1e5 Pa`, `nu = 0.3`) dropped onto the floor; `dt = 8.08e-4 s`;
  first floor impact around step 200
- **Raw data:** `jelly_{q,ck}.log` (one line per checkpoint),
  `jelly_{q,ck}.csv` (`--trace`: GPU and CPU energies every 50 steps)

```sh
./build/release/ckmpm --run --scene jelly --kernel q|ck --steps 5000 \
  --check-every 50 --trace jelly_q|ck.csv --trace-every 50 --no-pass-timers
```

## First violation (tolerances: position 1e-3, velocity 1e-2, F 1e-2)

| Kernel | Peak position (<= step 2000) | Peak velocity (<= 2000) | Peak F (<= 2000) | First violation | Failing metric there |
|---|---:|---:|---:|---|---|
| Q | 5.6e-5 | 2.4e-3 | 4.4e-4 | **step 2350** (1.90 s) | velocity 1.98e-2 |
| CK | 2.3e-4 | 2.7e-3 | 2.0e-3 | **step 2250** (1.82 s) | velocity 1.23e-2 |

Both kernels pass the 2000-step check used for `block`. The later violations
are chaotic divergence, not a GPU bug:

- From step 500 to 2000 the position error grows exponentially, by a factor
  of e every ~460 steps (Q) and ~255 steps (CK), starting from FP32-vs-FP64
  rounding (~1e-7). It crosses the tolerance while the jelly is bouncing and
  tumbling on the floor, where small differences decide the contact
  sequence.
- The GPU and CPU total energies stay within 6e-4 J of each other up to step
  2000; afterwards the gap is at most 2.2 J for Q (step 4450) and 0.07 J for
  CK. Neither run ever gains energy between samples (every 50 steps; at finer
  sampling small transient rises appear, see `../2026-12-05-energy-split/`).
- CK's position error stops growing (about 3e-3 from step 3000) once the cube
  settles; Q's keeps growing (0.14 at step 5000) because its cube is still
  bouncing.

Following the spec, the tolerances were not loosened; the first-violation
step is the result.

## Energy (GPU / CPU, J)

| Step | 0 | 500 | 1000 | 2000 | 3000 | 5000 |
|---|---:|---:|---:|---:|---:|---:|
| Q | 84.45 / 84.45 | 74.39 / 74.39 | 68.72 / 68.72 | 55.31 / 55.31 | 47.92 / 47.93 | 42.09 / 40.25 |
| CK | 84.45 / 84.45 | 73.51 / 73.51 | 60.96 / 60.96 | 45.79 / 45.79 | 38.60 / 38.66 | 35.62 / 35.55 |

CK loses more mechanical energy than Q in this drop (46 % vs 35 % lost by
step 2000), as it did on `block` (37 % vs 33 %). The FP64 reference shows the
same, so it comes from the method, not FP32. Where the energy goes was not
separated (impact on the slip floor vs. transfer dissipation); in the
contact-free cantilever CK dissipates *less* than Q
([`../2026-12-05-cantilever/`](../2026-12-05-cantilever/)).
