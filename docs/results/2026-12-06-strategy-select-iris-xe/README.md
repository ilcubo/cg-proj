# Init-time strategy selector vs fixed strategies (Iris Xe)

Spec §9 stretch: "init-time selector within 5 % of best fixed per scene, incl.
overhead". Selector: `--strategy select`, design in
[`docs/methods/p2g-strategies.md`](../../methods/p2g-strategies.md) §7.

- **Date (UTC):** 2026-12-06T08:15Z
- **Code:** `feat/strategy-select` on `41116fe` (the manifest says "dirty":
  the selector was uncommitted during the run; the committed code is the same)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3 (ANV,
  Vulkan 1.4.363), Linux 7.3.6-arch1-2, power mode `balanced`; release build
- **Candidates on this GPU:** G-link, G-coop width 16, G-coop width 32 (no
  S-atom: no float atomics)
- **Protocol:** as the validated Iris run: 5 randomized paired blocks, 32
  warm-up substeps, steps calibrated to >= 500 ms GPU, `--no-pass-timers`
- **Raw data:** [`raw/`](raw/), [`manifest.json`](manifest.json),
  [`run.log`](run.log); tables: [`report.md`](report.md)

```sh
python3 scripts/bench/run_bench.py --binary build/release/ckmpm \
  --out-dir docs/results/2026-12-06-strategy-select-iris-xe \
  --blocks 5 --warmup 32 --min-gpu-ms 500 \
  --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64 \
  --strategies glink gcoop16 gcoop select
python3 scripts/bench/report.py --input docs/results/2026-12-06-strategy-select-iris-xe \
  --out docs/results/2026-12-06-strategy-select-iris-xe/report.md
```

## Results

Median ms/substep (n = 5). "Overhead" is the selection's median cost per run:
GPU time of its warm-up and probe substeps, and wall time including creating
the three candidates' simulators. "Break-even" is the run length at which the
overhead is 5 % of the run at the best fixed strategy's speed,
overhead / (0.05 x best ms/substep).

| Case | Kernel | Best fixed | Best ms | Selector picked (5 runs) | Selector ms | Overhead GPU / wall (ms) | Break-even, GPU overhead | Break-even, wall overhead |
|---|---|---|---:|---|---:|---:|---:|---:|
| `block@32` | Q | G-link | 0.3165 | G-link x5 | 0.3190 | 129 / 167 | 8,172 steps (2.6 s GPU) | 10,525 steps |
| `block@32` | CK | G-link | 0.2509 | G-link x5 | 0.2446 | 105 / 152 | 8,346 (2.1 s) | 12,139 |
| `uniform@32` | Q | G-link | 0.6862 | G-link x5 | 0.6746 | 131 / 165 | 3,821 (2.6 s) | 4,794 |
| `uniform@32` | CK | G-link | 0.4799 | G-link x5 | 0.4748 | 131 / 167 | 5,453 (2.6 s) | 6,976 |
| `clustered@32` | Q | G-coop 16 | 0.6792 | G-coop 16 x5 | 0.6569 | 142 / 171 | 4,176 (2.8 s) | 5,028 |
| `clustered@32` | CK | G-coop 16 | 0.6447 | G-coop 16 x5 | 0.6578 | 151 / 190 | 4,671 (3.0 s) | 5,905 |
| `jelly@32` | Q | G-link | 0.2496 | G-link x5 | 0.2421 | 113 / 141 | 9,036 (2.3 s) | 11,331 |
| `jelly@32` | CK | G-link | 0.1883 | G-link x5 | 0.1830 | 124 / 161 | 13,220 (2.5 s) | 17,121 |
| `uniform@64` | Q | G-link | 2.9945 | G-link x5 | 3.0153 | 294 / 354 | 1,965 (5.9 s) | 2,361 |
| `uniform@64` | CK | G-link | 2.3428 | G-link x5 | 2.3571 | 307 / 362 | 2,620 (6.1 s) | 3,090 |
| `clustered@64` | Q | G-link | 3.2381 | G-link x5 | 3.2419 | 345 / 407 | 2,129 (6.9 s) | 2,513 |
| `clustered@64` | CK | G-link | 2.4370 | G-link x5 | 2.5322 | 227 / 290 | 1,866 (4.5 s) | 2,376 |

## Findings

1. **The choice is always right on Iris Xe:** in all 60 selector runs (12
   cases x 5) it picked the best fixed strategy of the three, including the
   two cases where G-coop 16 wins (`clustered@32`, both kernels). Its run speed
   is 0.967–1.039x the best fixed median, within the spread between blocks.
2. **Overhead decides the 5 % criterion:** 105–151 ms of GPU time at 32^3 (of
   which at least 100 ms is the clock warm-up) and 227–345 ms at 64^3.
3. **Stretch goal: met only for long enough runs.** With the GPU-time
   overhead, the selector is within 5 % of the best fixed strategy for runs of
   at least 1,866–13,220 substeps, i.e. 2.1–6.9 s of GPU time; with the wall
   overhead (pipeline creation too), 2,361–17,121 substeps. The benchmark's own
   runs (calibrated to ~0.5 s) are far shorter, so there the selector costs
   12–52 % more in total. The accuracy runs (5,000 substeps at 32^3) qualify
   for `uniform` and `clustered`, not for `block` and `jelly` (8,000–13,000
   needed).
4. Still to measure on the RTX 3050, where S-atom is a fourth candidate (not
   in the runbook sent on 2026-12-06).
