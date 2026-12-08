# Intel Iris Xe (Linux): strategy selector with S-atom-fx candidates

Evaluates the init-time P2G strategy selector (`--strategy select`) on Intel
Iris Xe after PR #50 added `satomfx-direct` and `satomfx` (subgroup-merged) to
the candidate list. This run is the authoritative source for Iris Xe selector
numbers, superseding
[`2026-12-06-strategy-select-iris-xe`](../2026-12-06-strategy-select-iris-xe/)
and the selector section of
[`2026-12-07-intel-iris-xe-linux-tty`](../2026-12-07-intel-iris-xe-linux-tty/)
(both predated S-atom-fx).

- **Date (local / UTC):** 2026-12-08 15:04–15:21 +07:00 (2026-12-08T08:04Z–08:21Z)
- **Commit:** `9740540e135d179af57700c1d36d9e557358f8a3` (`feat/select-satomfx`,
  PR #50), clean. Includes the S-atom-fx FMA shader fix.
- **GPU / driver:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3
  (ANV, Vulkan 1.4.363). Candidates on this GPU: `glink`, `gcoop16`, `gcoop`
  (width 32), `satomfx-direct`, `satomfx` (merged) — 5 candidates (`satom` is
  unsupported).
- **OS / machine:** Linux 7.3.7-arch1-1 x86_64, DMI product name `82EV`, on AC
- **Environment** ([`system.txt`](system.txt)): text console `/dev/tty1`, no
  `WAYLAND_DISPLAY` / `DISPLAY`; power profile `performance`.
- **Build:** `make release` (benchmark and selftest) and `make build` (debug
  validation runs).
- **Protocol:** 5 randomized paired blocks, 32 warm-up substeps, >= 500 ms GPU
  time per run (`--no-pass-timers` for completed time, separate pass-timer runs).
- **Data:** [`bench/`](bench/) (`manifest.json`, `raw/`, `report.md`),
  [`checks/`](checks/), [`validation/`](validation/), [`system.txt`](system.txt),
  [`run.log`](run.log).

Command (recorded in [`bench/manifest.json`](bench/manifest.json)):

```sh
python3 scripts/bench/run_bench.py --binary build/release/ckmpm \
  --out-dir <dir>/bench --blocks 5 --warmup 32 --min-gpu-ms 500 --kernels q ck \
  --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64 \
  --strategies glink gcoop16 gcoop satom satomfx-direct satomfx select
```

## Checks and validation

- [`checks/ctest.txt`](checks/ctest.txt): 1/1 PASS.
- [`checks/selftest.txt`](checks/selftest.txt): PASS.
- [`validation/`](validation/): 0 validation errors in all 5 debug runs
  (`selftest` and 4 `--strategy select` runs: Q/CK × `clustered`/`uniform`).

## Selector results (median GPU ms/substep, `--no-pass-timers`, n = 5)

"Best candidate" is the fastest plain strategy in the selector's candidate set
(`--fuse-grids` is not a selector option). "Sel / own pick" compares `--strategy
select` against the fixed run of the candidate it actually chose (sanity check).
"Break-even" = selection overhead / (0.05 × best candidate ms/substep): the run
length at which start-up overhead drops to 5% of the best candidate's runtime.

| Case | Kernel | Best candidate | Best ms | Picked (5 runs) | Select ms | Sel / best | Sel / own pick | Overhead GPU / wall (ms) | Break-even GPU (substeps) | Break-even wall (substeps) |
|---|---|---|---:|---|---:|---:|---:|---:|---:|---:|
| `block@32` | Q | `satomfx` (merged) | 0.2525 | `glink` ×5 | 0.2862 | **1.133** | 0.996 | 140 / 182 | 11,104 | 14,382 |
| `block@32` | CK | `satomfx` (merged) | 0.1419 | `satomfx` (merged) ×5 | 0.1361 | 0.959 | 0.959 | 126 / 169 | 17,790 | 23,786 |
| `clustered@32` | Q | `satomfx` (merged) | 0.5583 | `satomfx` (merged) ×5 | 0.5688 | 1.019 | 1.019 | 166 / 211 | 5,947 | 7,556 |
| `clustered@32` | CK | `satomfx` (merged) | 0.3647 | `satomfx` (merged) ×5 | 0.3694 | 1.013 | 1.013 | 145 / 189 | 7,974 | 10,368 |
| `jelly@32` | Q | `satomfx` (merged) | 0.1792 | `satomfx` (merged) ×5 | 0.1711 | 0.955 | 0.955 | 131 / 171 | 14,647 | 19,126 |
| `jelly@32` | CK | `satomfx` (merged) | 0.1062 | `satomfx` (merged) ×5 | 0.1130 | **1.065** | 1.065 | 121 / 159 | 22,881 | 29,981 |
| `uniform@32` | Q | `satomfx-direct` | 0.3713 | `satomfx-direct` ×5 | 0.3767 | 1.015 | 1.015 | 138 / 184 | 7,449 | 9,889 |
| `uniform@32` | CK | `satomfx-direct` | 0.3920 | `glink` ×5 | 0.4079 | 1.041 | 1.012 | 144 / 189 | 7,371 | 9,631 |
| `clustered@64` | Q | `satomfx` (merged) | 1.7653 | `satomfx` (merged) ×5 | 1.7243 | 0.977 | 0.977 | 251 / 328 | 2,847 | 3,721 |
| `clustered@64` | CK | `satomfx` (merged) | 1.5216 | `satomfx` (merged) ×5 | 1.5159 | 0.996 | 0.996 | 283 / 371 | 3,725 | 4,877 |
| `uniform@64` | Q | `satomfx-direct` | 1.7077 | `satomfx-direct` ×5 | 1.7276 | 1.012 | 1.012 | 302 / 376 | 3,539 | 4,401 |
| `uniform@64` | CK | `satomfx-direct` | 1.9461 | `satomfx-direct` ×5 | 1.9447 | 0.999 | 0.999 | 374 / 461 | 3,846 | 4,734 |

## Findings and caveats

- **Within 5% of best fixed candidate (post-selection steady state):** **10 / 12**
  cases. The two misses are `block@32` Q (1.133×: picks `glink` 5/5 during
  free-fall before impact) and `jelly@32` CK (1.065×: picks the best strategy
  `satomfx` merged 5/5, with 6.5% run-to-run spread on a 0.11 ms/substep case).
  `uniform@32` CK picks `glink` 5/5 instead of `satomfx-direct`, but stays
  within 5% (1.041×).
- **Sanity check (`Sel / own pick`):** 0.955–1.065 across all 12 cases (no
  memory-placement anomaly on Iris Xe).
- **Break-even run length:** **2,847–22,881 substeps** counting GPU overhead
  (**3,721–29,981 substeps** counting wall time). Longer than the 2026-12-07
  3-candidate range (2,021–6,452 GPU) because probing 5 candidates costs more
  start-up time (121–374 ms GPU, 159–461 ms wall) and S-atom-fx lowers the
  denominator (`best ms`).
- **Between-session drift:** absolute times here are 2–11% faster than the
  earlier morning campaign
  ([`2026-12-08-intel-iris-xe-linux-campaign`](../2026-12-08-intel-iris-xe-linux-campaign/))
  for both unchanged (`glink`, `gcoop`) and updated (`satomfx`) strategies;
  compare ratios only within a single run.
