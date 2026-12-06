# GPU vs CPU at every step of the 500-step beam (Iris Xe)

Spec §9 stretch goal for GPU vs CPU agreement: "every step of the 500-step
beam" (the minimum compares at declared checkpoints;
[`../2026-12-05-gpu-vs-cpu/`](../2026-12-05-gpu-vs-cpu/) checks every 50 steps).

- **Date:** 2026-12-06
- **Commit:** `41116fe` (`dev`, = v1.0.0 plus the back-merge)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3 (ANV,
  Vulkan 1.4.363), Linux 7.3.6-arch1-2; release build (`make release`), G-link
- **Tolerances (spec §8):** `pos_rmse_norm <= 1e-3`, `vel_rel_l2 <= 1e-2`,
  `F_rel_fro <= 1e-2`, all finite, `min det F > 0`
- **Raw data:** [`logs/`](logs/) (one line per step)

```sh
for sc in cantilever cantilever-small; do for k in q ck; do for c in 32 64; do
  ./build/release/ckmpm --run --scene $sc --kernel $k --cells $c --steps 500 \
    --check-every 1 --no-pass-timers > logs/beam-$sc-$k-$c.txt
done; done; done
```

## Results

Peak over the 500 checks (steps 1–500, dt 0.808 ms at 32^3, so 0.404 s of
simulated time at 32^3).

| Scene | Kernel | Cells | Checks | Peak pos | Peak vel | Peak F | Min det F | Result |
|---|---|---:|---:|---:|---:|---:|---:|---|
| `cantilever` (2,560 p) | Q | 32 | 500 | 5.32e-07 | 6.89e-06 | 2.47e-06 | 0.623 | PASS |
| `cantilever` (20,480 p) | Q | 64 | 500 | 6.89e-07 | 4.64e-06 | 2.38e-06 | 0.824 | PASS |
| `cantilever` (2,560 p) | CK | 32 | 500 | 1.83e-06 | 2.87e-04 | 3.59e-05 | 0.649 | PASS |
| `cantilever` (20,480 p) | CK | 64 | 500 | 4.87e-07 | 4.50e-06 | 5.73e-06 | 0.799 | PASS |
| `cantilever-small` (2,560 p) | Q | 32 | 500 | 1.80e-06 | 1.73e-04 | 2.10e-06 | 0.990 | PASS |
| `cantilever-small` (20,480 p) | Q | 64 | 500 | 2.06e-06 | 5.11e-04 | 3.21e-06 | 0.996 | PASS |
| `cantilever-small` (2,560 p) | CK | 32 | 500 | 1.56e-06 | 1.84e-04 | 1.94e-06 | 0.989 | PASS |
| `cantilever-small` (20,480 p) | CK | 64 | 500 | 1.95e-06 | 5.39e-04 | 2.82e-06 | 0.996 | PASS |

## Findings

1. **Stretch goal met on Iris Xe:** all 8 runs (both beams, both kernels,
   32^3 and 64^3) are inside every tolerance at every one of the 500 steps,
   with no validation errors.
2. **Margin:** the closest to a limit is the velocity error of
   `cantilever-small` CK at 64^3, 5.39e-4, 18x below 1e-2. Position and F stay
   at least 270x below theirs.
3. Not yet run on the RTX 3050 (not in the runbook sent on 2026-12-06).
