# RTX 3050 Laptop (Windows): final full campaign (with dedicated grid memory)

Authoritative benchmark, selector, and verification run on the NVIDIA RTX 3050
Laptop GPU after PR #48 (`--fuse-grids`), PR #49 (`--strategy satomfx` + FMA
fix), PR #50 (S-atom-fx selector candidates), and PR #51 (dedicated
`VkDeviceMemory` for the grid buffer on NVIDIA; see
[`docs/methods/gpu-memory.md`](../../methods/gpu-memory.md) and
[`2026-12-08-rtx3050-grid-placement`](../2026-12-08-rtx3050-grid-placement/)).

**All RTX 3050 timing, strategy, CK-vs-Q, fusion, and selector numbers come from
this directory.** It supersedes every earlier RTX 3050 timing run (all of which
had the VMA 32 MiB grid-placement slowdown):
- [`2026-12-06-rtx3050-laptop-windows`](../2026-12-06-rtx3050-laptop-windows/)
- [`2026-12-06-rtx3050-laptop-windows-128`](../2026-12-06-rtx3050-laptop-windows-128/)
- [`2026-12-06-rtx3050-laptop-windows-ablations`](../2026-12-06-rtx3050-laptop-windows-ablations/)
- [`2026-12-07-rtx3050-laptop-windows-gaps`](../2026-12-07-rtx3050-laptop-windows-gaps/) (timing and selector sections; correctness checks remain valid, and viewer fps are pre-fix lower bounds)

- **Date (local / UTC):** 2026-12-08 16:16–17:27 +07:00 (2026-12-08T09:16Z–10:27Z)
- **Commit:** `0395f2289dc6e77c83b68b71ae18e736ff206d49` (`exp/campaign-final`,
  tree-identical to `dev` at `1525257`). `dirty: true` in `manifest.json` is
  from untracked helper scripts and the output directory; the built commit is
  recorded in [`machine/system.txt`](machine/system.txt).
- **GPU / driver:** NVIDIA GeForce RTX 3050 Laptop GPU (4 GB), NVIDIA 610.91
  (Vulkan 1.4.341), `shaderBufferFloat32AtomicAdd` supported,
  **`grid memory: dedicated`** ([`checks/grid-memory.txt`](checks/grid-memory.txt)).
- **OS / machine:** Microsoft Windows 11 Home Single Language (10.0.26300),
  ASUS TUF Gaming F15 FX506HCB, on AC, power scheme `Turbo`, no background
  GPU/CPU apps ([`machine/system.txt`](machine/system.txt)).
- **Build:** MSVC, presets `debug` (validation) and `release` (checks +
  benchmark); [`build.txt`](build.txt).
- **Protocol:** 5 randomized paired blocks, 32 warm-up substeps, >= 500 ms GPU
  time per run (`--no-pass-timers` for completed time, separate pass-timer runs).
- **Data:** [`bench/`](bench/) (`manifest.json`, `raw/`, `report.md`),
  [`tables.md`](tables.md) (paired per-block `+fused` savings and CK per-pass
  tables), [`checks/`](checks/), [`validation/`](validation/),
  [`machine/`](machine/), [`summary.txt`](summary.txt),
  [`build.txt`](build.txt), [`bench.log`](bench.log). Local Windows paths were
  scrubbed to repository-relative paths or `%USERPROFILE%`.

Command (recorded in [`bench/manifest.json`](bench/manifest.json)):

```sh
python scripts/bench/run_bench.py --binary build/release/ckmpm.exe --adapter 3050 \
  --out-dir <dir>/bench --blocks 5 --warmup 32 --min-gpu-ms 500 --kernels q ck \
  --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64 uniform:128 clustered:128 \
  --strategies glink glink+fused gcoop16 gcoop16+fused gcoop satom satom+fused \
    satomfx-direct satomfx satomfx+fused select
```

## Checks and validation

- [`summary.txt`](summary.txt): build (0.4 min), tests (0.4 min), validation
  (0.8 min), bench (69.5 min) — all OK.
- [`checks/ctest.txt`](checks/ctest.txt): 1/1 PASS.
- [`checks/selftest.txt`](checks/selftest.txt): PASS, including
  `satomfx_bitwise[ck]` (run twice identical, merged vs direct identical,
  overflow 0), `satomfx_fused_bitwise[ck]` (fused vs per-grid identical),
  `satomfx_overflow_detect`, and `select` (6 probes, reset=true).
- [`checks/grid-memory.txt`](checks/grid-memory.txt): confirms
  `grid memory: dedicated (docs/methods/gpu-memory.md)`.
- [`validation/`](validation/): 0 validation errors in all 6 debug runs
  (`selftest`, `selftest-shader-heuristic`, and 4 `--strategy select` runs:
  Q/CK × `clustered`/`uniform`).

## Best plain P2G strategy per case (median GPU ms/substep, `--no-pass-timers`)

The winner changes with scene, grid, and kernel: `satomfx` (merged or direct)
wins 7 of 16 cells, `satom` (float atomics) wins 5, and `glink` wins 4. Best
over `glink`: 1.00–2.74×.

| Case | Kernel | Best plain strategy | Best (ms) | G-link (ms) | Best vs G-link |
|---|---|---|---:|---:|---:|
| `block` 32^3 | Q | `satom` | 0.1087 | 0.1275 | 1.17× |
| `block` 32^3 | CK | `glink` | 0.0830 | 0.0830 | 1.00× |
| `clustered` 32^3 | Q | `satomfx` (merged) | 0.2431 | 0.6225 | 2.56× |
| `clustered` 32^3 | CK | `satomfx-direct` | 0.1779 | 0.3172 | 1.78× |
| `jelly` 32^3 | Q | `satomfx-direct` | 0.0628 | 0.1105 | 1.76× |
| `jelly` 32^3 | CK | `satom` | 0.0662 | 0.0761 | 1.15× |
| `uniform` 32^3 | Q | `satomfx` (merged) | 0.1322 | 0.2170 | 1.64× |
| `uniform` 32^3 | CK | `satomfx` (merged) | 0.1476 | 0.1650 | 1.12× |
| `clustered` 64^3 | Q | `satomfx` (merged) | 0.8196 | 2.1518 | 2.63× |
| `clustered` 64^3 | CK | `satom` | 0.6448 | 1.4310 | 2.22× |
| `uniform` 64^3 | Q | `satomfx-direct` | 0.7796 | 1.2184 | 1.56× |
| `uniform` 64^3 | CK | `glink` | 1.0546 | 1.0546 | 1.00× |
| `clustered` 128^3 | Q | `satom` | 3.2030 | 8.7887 | 2.74× |
| `clustered` 128^3 | CK | `satom` | 2.6944 | 7.2301 | 2.68× |
| `uniform` 128^3 | Q | `glink` | 6.6549 | 6.6549 | 1.00× |
| `uniform` 128^3 | CK | `glink` | 7.0738 | 7.0738 | 1.00× |

## CK vs Q at matched resolution (Q / CK ratio; > 1 means CK faster)

| Case | Same strategy (`glink`) | Each at best plain | Each at best (CK may use `--fuse-grids`) |
|---|---:|---:|---:|
| `block` 32^3 | 1.54 | 1.31 (`satom` / `glink`) | 1.41 (`satom` / `glink+fused`) |
| `clustered` 32^3 | 1.96 | 1.37 (`satomfx` / `satomfx-direct`) | 1.37 (`satomfx` / `satomfx-direct`) |
| `jelly` 32^3 | 1.45 | 0.95 (`satomfx-direct` / `satom`) | 1.11 (`satomfx-direct` / `glink+fused`) |
| `uniform` 32^3 | 1.32 | 0.90 (`satomfx` / `satomfx`) | 0.92 (`satomfx` / `satomfx+fused`) |
| `clustered` 64^3 | 1.50 | 1.27 (`satomfx` / `satom`) | 1.31 (`satomfx` / `satom+fused`) |
| `uniform` 64^3 | 1.16 | 0.74 (`satomfx-direct` / `glink`) | 0.76 (`satomfx-direct` / `glink+fused`) |
| `clustered` 128^3 | 1.22 | 1.19 (`satom` / `satom`) | 1.19 (`satom` / `satom`) |
| `uniform` 128^3 | 0.94 | 0.94 (`glink` / `glink`) | 0.94 (`glink` / `glink`) |

## CK `--fuse-grids` savings (paired per-block median, [`tables.md`](tables.md))

- CK `glink`: +29.6% (`clustered` 32^3), +18.4% (`jelly` 32^3), +15.3% (`block`
  32^3), +5.1% (`uniform` 32^3), +4.2% (`clustered` 64^3), +2.9% (`uniform`
  64^3), +0.3% (`clustered` 128^3), +1.7% (`uniform` 128^3).
- CK `satomfx`: +8.2% on `block` 32^3; +0.1% to +2.3% on all other cases.
- CK `satom`: −0.1% to +3.0%.

## Strategy selector (6 candidates: `glink`, `gcoop16`, `gcoop`, `satom`, `satomfx-direct`, `satomfx`)

"Best candidate" excludes `+fused` (not a selector option). "Sel / own pick"
checks `--strategy select` against the fixed run of its own chosen candidate
(0.93–1.06× across all 16 cells, confirming the grid-placement bug is gone).

| Case | K | Best candidate | Best ms | Picked (5 runs) | Select ms | Sel / best | Sel / own pick | Overhead GPU / wall (ms) | Break-even GPU (substeps) | Break-even wall (substeps) |
|---|---|---|---:|---|---:|---:|---:|---:|---:|---:|
| `block@32` | Q | `satom` | 0.1087 | `satom` ×5 | 0.1024 | 0.942 | 0.942 | 56 / 78 | 10,297 | 14,322 |
| `block@32` | CK | `glink` | 0.0830 | `satomfx-direct` ×5 | 0.0794 | 0.957 | 0.926 | 42 / 65 | 10,067 | 15,710 |
| `clustered@32` | Q | `satomfx` (merged) | 0.2431 | `satomfx` (merged) ×5 | 0.2446 | 1.007 | 1.007 | 135 / 165 | 11,121 | 13,547 |
| `clustered@32` | CK | `satomfx-direct` | 0.1779 | `satomfx-direct` ×5 | 0.1878 | **1.056** | 1.056 | 122 / 151 | 13,708 | 16,930 |
| `jelly@32` | Q | `satomfx-direct` | 0.0628 | `satom` ×5 | 0.0715 | **1.137** | 0.939 | 49 / 71 | 15,608 | 22,473 |
| `jelly@32` | CK | `satom` | 0.0662 | `satomfx` ×4, `satomfx-direct` ×1 | 0.0772 | **1.167** | 0.936 | 35 / 57 | 10,617 | 17,115 |
| `uniform@32` | Q | `satomfx` (merged) | 0.1322 | `satomfx` ×4, `satomfx-direct` ×1 | 0.1275 | 0.965 | 0.965 | 85 / 110 | 12,831 | 16,680 |
| `uniform@32` | CK | `satomfx` (merged) | 0.1476 | `satomfx` ×3, `satom` ×2 | 0.1418 | 0.961 | 0.961 | 77 / 105 | 10,502 | 14,193 |
| `clustered@64` | Q | `satomfx` (merged) | 0.8196 | `satomfx-direct` ×4, `satom` ×1 | 0.8487 | 1.036 | 1.031 | 201 / 262 | 4,895 | 6,398 |
| `clustered@64` | CK | `satom` | 0.6448 | `satom` ×5 | 0.6411 | 0.994 | 0.994 | 202 / 255 | 6,262 | 7,907 |
| `uniform@64` | Q | `satomfx-direct` | 0.7796 | `satomfx` (merged) ×5 | 0.8150 | 1.045 | 1.027 | 228 / 281 | 5,849 | 7,220 |
| `uniform@64` | CK | `glink` | 1.0546 | `glink` ×5 | 1.1056 | 1.048 | 1.048 | 314 / 369 | 5,963 | 7,005 |
| `clustered@128` | Q | `satom` | 3.2030 | `satom` ×4, `satomfx-direct` ×1 | 3.2808 | 1.024 | 1.024 | 645 / 808 | 4,025 | 5,043 |
| `clustered@128` | CK | `satom` | 2.6944 | `satom` ×5 | 2.7626 | 1.025 | 1.025 | 702 / 893 | 5,214 | 6,625 |
| `uniform@128` | Q | `glink` | 6.6549 | `satomfx-direct` ×4, `glink` ×1 | 7.4905 | **1.126** | 1.002 | 1299 / 1470 | 3,904 | 4,417 |
| `uniform@128` | CK | `glink` | 7.0738 | `glink` ×5 | 7.2425 | 1.024 | 1.024 | 1421 / 1608 | 4,016 | 4,547 |

- **Within 5% of best fixed candidate:** **12 / 16** cases. Misses: `jelly@32` Q
  (1.137×, picks `satom` 5/5), `jelly@32` CK (1.167×, picks `satomfx`),
  `uniform@128` Q (1.126×, picks `satomfx-direct` 4/5 while `glink` is best),
  and `clustered@32` CK (1.056×, picks the best strategy `satomfx-direct` 5/5,
  slightly above 1.05 due to block noise).
- **Break-even run length:** **3,904–15,608 substeps** (GPU overhead) /
  **4,417–22,473 substeps** (wall overhead).
- **Between-session caveat:** G-link and G-coop were 5–9% slower in this
  session than in the morning diagnosis runs on the same laptop while
  memory-bound passes stayed flat; compare ratios only within one run.
