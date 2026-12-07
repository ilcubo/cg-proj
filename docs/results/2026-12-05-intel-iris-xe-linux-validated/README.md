# Intel Iris Xe (Linux): P2G strategy and kernel benchmark (validated physics)

Supersedes the preliminary run in
[`../2026-12-05-intel-iris-xe-linux/`](../2026-12-05-intel-iris-xe-linux/),
which was measured before the slip-wall fix and the GPU-vs-CPU validation
([`../2026-12-05-gpu-vs-cpu/`](../2026-12-05-gpu-vs-cpu/)).

- **Status:** validated physics (GPU matches the CPU reference on `block`, both
  kernels, 2000 steps)
- **Date (UTC):** 2026-12-05T09:42Z
- **Commit:** `33a5142` (`dev` after PRs #3–#9; "dirty" in the report only
  because the output folder was untracked during the run)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2)
- **Driver:** Mesa 26.3.1-arch1.3 (ANV, Vulkan 1.4.363)
- **OS:** Linux 7.3.6-arch1-2 x86_64
- **Power mode:** `balanced` (`powerprofilesctl get`), same as the preliminary run
- **Build:** `make release` (GCC 16.2.1, no validation layers)
- **S-atom:** not supported (`shaderBufferFloat32AtomicAdd = false` on ANV);
  probed, rejected with a clear error, skipped
- **Protocol:** 5 randomized paired blocks, 32 warm-up substeps, steps
  calibrated per case to >= 500 ms GPU time; timing runs with
  `--no-pass-timers`, separate runs with pass timers for the breakdown
- **Raw data:** [`raw/`](raw/), [`manifest.json`](manifest.json); tables:
  [`report.md`](report.md)

## Commands

```sh
make release
python3 scripts/bench/run_bench.py --binary build/release/ckmpm \
  --out-dir docs/results/2026-12-05-intel-iris-xe-linux-validated \
  --blocks 5 --warmup 32 --min-gpu-ms 500 \
  --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64
python3 scripts/bench/report.py \
  --input docs/results/2026-12-05-intel-iris-xe-linux-validated \
  --out docs/results/2026-12-05-intel-iris-xe-linux-validated/report.md
```

## Findings

Median ms/substep, IQR <= 0.26 ms everywhere (n = 5 per configuration).

1. **CK vs Q, each at its best strategy:** CK is faster on 5 of 6 cases:
   `block@32` +26.2 %, `uniform@32` +29.5 %, `jelly@32` +18.4 %,
   `uniform@64` **+22.3 %** (3.187 -> 2.475 ms), `clustered@64` **+23.4 %**
   (3.447 -> 2.639 ms). The exception is `clustered@32`, where Q with G-coop
   (0.759 ms) beats CK's best, G-link (0.792 ms), by 4.3 %.
2. **Where the time goes (G-link, pass-timer runs):** `p2g` is 58–91 % of a
   substep. CK's `p2g` takes 0.60–0.72x Q's time (each node gathers from
   2 grids x 8 cells instead of 27 cells), while its `clear` and
   `grid_update` take 1.9–2.8x Q's (two grids instead of one).
3. **G-coop vs G-link:** G-coop only wins where cells are dense:
   `clustered@32` Q, `p2g` 2.02x faster (1.091 -> 0.541 ms, 1.60x for the
   whole substep); CK 1.21x on `p2g`, but the binning passes eat the gain
   (0.95x whole substep). Everywhere else G-coop is slower, worst on
   `uniform@64` (0.14x for CK), because it launches one workgroup per grid
   node, most of them empty.
4. **Spec section 9 criteria (this device):** best P2G strategy >= 1.2x faster
   `p2g` than G-link on >= 1 scene: **met** (2.02x). CK >= 10 % lower
   ms/substep than Q at 64^3: **met** (22.3 %, 23.4 %).

128^3 (`uniform`, `clustered`): [`../2026-12-05-intel-iris-xe-linux-128/`](../2026-12-05-intel-iris-xe-linux-128/)
(CK's saving falls to 13.6 % and 5.5 %).

## Addendum (2026-12-06): CK vs Q with the same strategy

Spec §9 defines the CK-vs-Q metric "same Δx, dt, strategy"; finding 1 above
compares each kernel at its own best strategy. Same data
([`raw/`](raw/) timing runs, and the 128^3 run in
[`../2026-12-05-intel-iris-xe-linux-128/raw/`](../2026-12-05-intel-iris-xe-linux-128/raw/)),
median ms/substep, n = 5 each, ratio = Q / CK (above 1: CK faster):

| Case | G-link Q | G-link CK | **G-link Q/CK** | G-coop Q | G-coop CK | G-coop Q/CK |
|---|---:|---:|---:|---:|---:|---:|
| `block@32` | 0.340 | 0.251 | **1.355** | 0.470 | 0.575 | 0.817 |
| `uniform@32` | 0.712 | 0.502 | **1.419** | 1.115 | 1.234 | 0.903 |
| `clustered@32` | 1.211 | 0.792 | **1.529** | 0.759 | 0.832 | 0.912 |
| `jelly@32` | 0.251 | 0.204 | 1.226 | 0.390 | 0.526 | 0.741 |
| `uniform@64` | 3.186 | 2.475 | 1.287 | 8.248 | 11.314 | 0.729 |
| `clustered@64` | 3.447 | 2.638 | **1.306** | 3.888 | 4.900 | 0.793 |
| `uniform@128` | 16.010 | 15.127 | 1.058 | 61.472 | 82.438 | 0.746 |
| `clustered@128` | 14.328 | 12.386 | 1.157 | 21.402 | 31.142 | 0.687 |

- **Minimum (>= 10 % lower at 64^3, same strategy): met with G-link** (22.3 %
  `uniform`, 23.4 % `clustered`), **not with G-coop**, where CK is slower in
  every case (G-coop width 32 here; CK's best width is 8–16, see
  [`../2026-12-05-p2g-ablations-iris-xe/`](../2026-12-05-p2g-ablations-iris-xe/)).
- **Stretch (>= 1.3x on at least one GPU): met on Iris Xe with G-link**, on
  4 of 8 cases (1.306–1.529x), including `clustered@64`.

## Change from the preliminary run

| Case (best strategy each) | Preliminary CK saving | Validated CK saving |
|---|---:|---:|
| `uniform@64` | 26.7 % | 22.3 % |
| `clustered@64` | 34.9 % | 23.4 % |
| `clustered@32` `p2g` G-coop speedup, Q | 2.31x | 2.02x |

Most of the change is Q getting faster at 64^3 (3.62 -> 3.19 ms `uniform`,
4.04 -> 3.45 ms `clustered`; CK 2.65 -> 2.48 and 2.63 -> 2.64 ms). The code
differs between the two runs (the slip-wall and G2P-clamp fix, plus the
integration changes), so the cause was not isolated; the preliminary numbers
overstated CK's advantage and should not be quoted.
