# Intel Iris Xe (Linux): 128^3 scaling run

Completes the resolution ablation (spec section 8, ablation 3) for
`uniform` and `clustered`; 32^3 and 64^3 are in
[`../2026-12-05-intel-iris-xe-linux-validated/`](../2026-12-05-intel-iris-xe-linux-validated/).

- **Date (UTC):** 2026-12-05T10:30Z
- **Commit:** `6ec13ca` (`exp/energy-budget`: `dev` `91f86c2` plus the
  `--trace` wall-gap column, which a benchmark run does not execute)
- **GPU / driver / OS:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa
  26.3.1-arch1.3 (ANV, Vulkan 1.4.363), Linux 7.3.6-arch1-2
- **Power mode:** `balanced`; load average 0.7 at the start
- **Build:** `make release`
- **Protocol:** as the 32/64^3 run (5 randomized paired blocks, 32 warm-up
  substeps, >= 500 ms GPU time per run, which here is only 48 substeps);
  S-atom unsupported on this GPU, skipped
- **Raw data:** [`raw/`](raw/), [`manifest.json`](manifest.json); tables:
  [`report.md`](report.md)

```sh
python3 scripts/bench/run_bench.py --binary build/release/ckmpm \
  --out-dir docs/results/2026-12-05-intel-iris-xe-linux-128 \
  --blocks 5 --warmup 32 --min-gpu-ms 500 --cases uniform:128 clustered:128
python3 scripts/bench/report.py --input docs/results/2026-12-05-intel-iris-xe-linux-128 \
  --out docs/results/2026-12-05-intel-iris-xe-linux-128/report.md
```

## Scaling (each kernel at its best strategy, median ms/substep)

262,144 particles at 128^3 (65,536 at 64^3, 16,384 at 32^3).

| Scene | Grid | Q (ms) | CK (ms) | CK saving |
|---|---|---:|---:|---:|
| uniform | 32^3 | 0.712 | 0.502 | 29.5 % |
| uniform | 64^3 | 3.187 | 2.475 | 22.3 % |
| uniform | 128^3 | 16.01 (IQR 0.85) | 15.13 (IQR 1.09) | 5.5 % (within the IQRs) |
| clustered | 32^3 | 0.759 (G-coop) | 0.792 | −4.3 % |
| clustered | 64^3 | 3.447 | 2.639 | 23.4 % |
| clustered | 128^3 | 14.33 (IQR 1.00) | 12.39 (IQR 0.59) | 13.6 % |

G-link is the best strategy for both kernels at 128^3; G-coop is 1.5–5.4x
slower per substep (one workgroup per grid node, most of them empty).

## Per-pass breakdown at 128^3 (G-link, ms/substep)

| Scene | Kernel | clear | material | p2g | grid_update | g2p | sum |
|---|---|---:|---:|---:|---:|---:|---:|
| uniform | Q | 0.62 | 1.30 | 11.26 | 0.93 | 2.32 | 16.43 |
| uniform | CK | 1.53 | 1.62 | 6.85 | 1.99 | 3.32 | 15.31 |
| clustered | Q | 0.70 | 1.08 | 11.16 | 0.56 | 1.03 | 14.52 |
| clustered | CK | 1.56 | 1.16 | 7.82 | 1.11 | 1.02 | 12.67 |

## Findings

1. **CK's advantage shrinks at 128^3.** The saving falls from 22–23 % at
   64^3 to 13.6 % (`clustered`) and 5.5 % (`uniform`, not distinguishable
   from run-to-run spread with 5 blocks).
2. **Why, from the passes:** CK's `p2g` stays 0.61x (`uniform`) and 0.70x
   (`clustered`) of Q's, but its two grids make `clear` 2.2–2.5x and
   `grid_update` 2.0–2.1x Q's, and these whole-grid passes grow with the
   node count (2 x 129^3 = 4.3 M nodes for CK) while the particle count
   grows only 4x per doubling. On `uniform`, which fills only 12 % of the
   cells at 128^3, CK's `g2p` is also 1.43x slower than Q's (3.32 vs 2.32 ms;
   at 64^3 it was 0.81x); the cause (e.g. cache misses on two grids) was not
   measured. This is the trade-off the spec's risk list predicted (section
   11: "two grids double grid-pass cost while P2G/G2P touch fewer nodes").
3. **Spec criterion (CK >= 10 % lower ms/substep at 64^3):** unaffected,
   still met at 64^3; at 128^3 it would be met for `clustered` only.
4. Memory: Q 86 MiB, CK 128 MiB (G-link), within Iris Xe's shared memory.
