# Intel Iris Xe (Linux): full campaign with S-atom-fx and fused grids

Full 8-case P2G strategy and kernel benchmark on Intel Iris Xe (Linux), adding
S-atom-fx (`satomfx`, `satomfx-direct`, PR #49) and CK fused grid dispatch
(`+fused`, PR #48) to the existing gather strategies (`glink`, `gcoop16`,
`gcoop`). For strategy comparisons on Iris Xe, this run supersedes
[`2026-12-06-intel-iris-xe-linux-rerun`](../2026-12-06-intel-iris-xe-linux-rerun/)
and [`2026-12-07-intel-iris-xe-linux-tty`](../2026-12-07-intel-iris-xe-linux-tty/)
(which did not have S-atom-fx). The 2026-12-07 text-console run remains the
source for ablations and desktop-vs-console checks not repeated here.

> **Do not quote this directory's `select` rows:** this campaign was measured on
> commit `34c0da9` before S-atom-fx was added to the selector's candidate list
> (PR #50). All Iris Xe selector numbers come from
> [`2026-12-08-strategy-select-iris-xe`](../2026-12-08-strategy-select-iris-xe/).

- **Date (local / UTC):** 2026-12-08 12:35–13:16 +07:00 (2026-12-08T05:35Z–06:16Z)
- **Commit:** `34c0da9ddeb60cab27a9bd041552e9d842023ced` (`exp/campaign-fused-fx`),
  clean
- **GPU / driver:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3
  (ANV, Vulkan 1.4.363). Float32 atomics (`shaderBufferFloat32AtomicAdd`) not
  supported, so `satom` / `satom+fused` are skipped automatically.
- **OS / machine:** Linux 7.3.7-arch1-1 x86_64, DMI product name `82EV`, on AC
- **Environment** ([`system.txt`](system.txt)): text console `/dev/tty1`, no
  `WAYLAND_DISPLAY` / `DISPLAY`; power profile `performance`.
- **Build:** `make release` (timings, checks, bitwise, overflow) and `make build`
  (debug validation runs).
- **Protocol:** 5 randomized paired blocks, 32 warm-up substeps, >= 500 ms GPU
  time per run (`--no-pass-timers` for completed time, separate pass-timer runs
  for the per-pass breakdown).
- **Data:** [`bench/`](bench/) (`manifest.json`, `raw/`, `report.md`),
  [`tables.md`](tables.md) (paired per-block `+fused` savings and CK per-pass
  tables), [`checks/`](checks/), [`validation/`](validation/),
  [`bitwise/`](bitwise/), [`bitwise.txt`](bitwise.txt),
  [`overflow.txt`](overflow.txt), [`system.txt`](system.txt),
  [`run.log`](run.log).

Command (recorded in [`bench/manifest.json`](bench/manifest.json)):

```sh
python3 scripts/bench/run_bench.py --binary build/release/ckmpm \
  --out-dir <dir>/bench --blocks 5 --warmup 32 --min-gpu-ms 500 --kernels q ck \
  --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64 uniform:128 clustered:128 \
  --strategies glink glink+fused gcoop16 gcoop16+fused gcoop satom satom+fused \
    satomfx-direct satomfx satomfx+fused select
```

## Caveats

- **Pre-FMA-fix S-atom-fx shader:** `34c0da9` predates the NVIDIA FMA shader fix
  in `shaders/p2g_satom_fx.glsl` (`precise` + explicit column-by-scalar matrix
  product). Comparing against
  [`2026-12-08-strategy-select-iris-xe`](../2026-12-08-strategy-select-iris-xe/)
  (commit `9740540`, with the fix), S-atom-fx moved by the same between-session
  amount as the unchanged G-link and G-coop code (2–11% faster in the afternoon
  session), so there is no measurable speed effect on Iris Xe. The shipped code
  is `dev` at `1525257`.
- **Compare within one run only:** absolute ms drifted 2–11% between sessions on
  this machine while memory-bound passes (`clear_grid`, `material`) stayed flat.
  Within this run, block-by-block medians agree within about ±2%.

## Correctness, validation, bitwise reproducibility, and overflow

- **Unit tests and selftest** ([`checks/ctest.txt`](checks/ctest.txt),
  [`checks/selftest.txt`](checks/selftest.txt)): `ctest` 1/1 PASS; release
  selftest PASS.
- **Validation layers** ([`validation/`](validation/)): 0 validation errors in
  all 10 debug runs (`selftest`, `selftest-shader-heuristic`, and 8 `--run`
  configurations covering Q/CK × `satomfx`, `satomfx-direct`, `+fused`,
  `glink+fused`, `gcoop+fused`, `gcser+fused`).
- **GPU vs CPU reference** ([`checks/check-*.txt`](checks/)): 2,000 steps of
  `block`, checked every 50 steps: PASS with 0 violations and 0 overflow for
  `q satomfx`, `ck satomfx`, `ck satomfx+fused`, `ck glink+fused`, and
  `ck gcoop+fused`.
- **Bitwise reproducibility** ([`bitwise.txt`](bitwise.txt),
  [`bitwise/`](bitwise/)): running twice gives identical snapshot hashes for
  S-atom-fx, and merged equals direct (and fused for CK):
  - Q `satomfx` (run 1, run 2, direct): `0dc695f22d6e3802` (all 3 identical;
    contrast Q `glink` run twice: `4ba9dc26ef3a06dd` vs `6e66f5c4f525fff4`).
  - CK `satomfx` (run 1, run 2, direct, fused): `23e71be9a2b7f92b` (all 4
    identical; contrast CK `glink` run twice: `a7e2c2b6865db717` vs
    `72360a7f6f98a105`).
- **Fixed-point overflow sweep** ([`overflow.txt`](overflow.txt)): all 8 scenes
  × 32^3 and 64^3 × Q and CK (32 runs): `fx_overflow: 0 node updates` in every
  run.

## Best plain P2G strategy per case (median GPU ms/substep, `--no-pass-timers`)

S-atom-fx wins all 16 case × kernel cells (1.07–2.01× faster than G-link):
subgroup-merged wins `block`, `clustered`, and `jelly`; direct wins `uniform`.

| Case | Kernel | Best plain strategy | Best (ms) | G-link (ms) | Best vs G-link |
|---|---|---|---:|---:|---:|
| `block` 32^3 | Q | `satomfx` (merged) | 0.2677 | 0.3114 | 1.16× |
| `block` 32^3 | CK | `satomfx` (merged) | 0.1435 | 0.2302 | 1.60× |
| `clustered` 32^3 | Q | `satomfx` (merged) | 0.5717 | 1.1063 | 1.93× |
| `clustered` 32^3 | CK | `satomfx` (merged) | 0.3718 | 0.7485 | 2.01× |
| `jelly` 32^3 | Q | `satomfx` (merged) | 0.1950 | 0.2347 | 1.20× |
| `jelly` 32^3 | CK | `satomfx` (merged) | 0.1086 | 0.1788 | 1.65× |
| `uniform` 32^3 | Q | `satomfx-direct` | 0.4119 | 0.6253 | 1.52× |
| `uniform` 32^3 | CK | `satomfx-direct` | 0.4210 | 0.4489 | 1.07× |
| `clustered` 64^3 | Q | `satomfx` (merged) | 1.7870 | 3.1252 | 1.75× |
| `clustered` 64^3 | CK | `satomfx` (merged) | 1.6003 | 2.3727 | 1.48× |
| `uniform` 64^3 | Q | `satomfx-direct` | 1.8828 | 2.7897 | 1.48× |
| `uniform` 64^3 | CK | `satomfx-direct` | 2.0336 | 2.2509 | 1.11× |
| `clustered` 128^3 | Q | `satomfx` (merged) | 7.3688 | 14.0420 | 1.91× |
| `clustered` 128^3 | CK | `satomfx` (merged) | 8.5909 | 12.1967 | 1.42× |
| `uniform` 128^3 | Q | `satomfx-direct` | 8.2885 | 15.9117 | 1.92× |
| `uniform` 128^3 | CK | `satomfx-direct` | 13.2458 | 14.6884 | 1.11× |

## CK vs Q at matched resolution (Q / CK ratio; > 1 means CK faster)

| Case | Same strategy (`glink`) | Each at best plain | Each at best (CK may use `--fuse-grids`) |
|---|---:|---:|---:|
| `block` 32^3 | 1.35 | 1.87 (`satomfx` / `satomfx`) | 1.93 (`satomfx` / `satomfx+fused`) |
| `clustered` 32^3 | 1.48 | 1.54 (`satomfx` / `satomfx`) | 1.54 (`satomfx` / `satomfx`) |
| `jelly` 32^3 | 1.31 | 1.80 (`satomfx` / `satomfx`) | 1.80 (`satomfx` / `satomfx`) |
| `uniform` 32^3 | 1.39 | 0.98 (`satomfx-direct` / `satomfx-direct`) | 0.98 (`satomfx-direct` / `satomfx-direct`) |
| `clustered` 64^3 | 1.32 | 1.12 (`satomfx` / `satomfx`) | 1.13 (`satomfx` / `satomfx+fused`) |
| `uniform` 64^3 | 1.24 | 0.93 (`satomfx-direct` / `satomfx-direct`) | 0.93 (`satomfx-direct` / `satomfx-direct`) |
| `clustered` 128^3 | 1.15 | 0.86 (`satomfx` / `satomfx`) | 0.86 (`satomfx` / `satomfx`) |
| `uniform` 128^3 | 1.08 | 0.63 (`satomfx-direct` / `satomfx-direct`) | 0.63 (`satomfx-direct` / `satomfx-direct`) |

Why Q overtakes CK on `uniform` and `128^3` when both use S-atom-fx (pass-timer
medians from [`bench/raw/`](bench/raw/)):
- In `uniform` 128^3, `satomfx-direct` cuts Q's 27-node `p2g` from 10.71 to
  3.33 ms (3.22×), whereas CK's two 8-node grids drop only from 6.48 to 4.81 ms
  (1.35×), leaving Q with a faster `p2g` as well as half the `clear_grid`
  (0.59 vs 1.43 ms) and `grid_update` (0.96 vs 2.11 ms) cost and lower `g2p`
  (2.18 vs 3.30 ms).
- In `clustered` 128^3, CK `satomfx` still has a faster `p2g` than Q `satomfx`
  (3.01 vs 3.71 ms), but CK's two grids cost +0.84 ms more in `clear_grid`
  (1.50 vs 0.65 ms) and +1.10 ms more in `grid_update` (2.01 vs 0.91 ms, where
  fixed-point dequantization adds work on both grids).

## CK `--fuse-grids` savings (paired per-block median, [`tables.md`](tables.md))

- CK `glink`: +24.5% (`clustered` 32^3), +16.6% (`jelly` 32^3), +12.6% (`block`
  32^3), +3.8% (`clustered` 64^3), +1.3% (`uniform` 32^3), +0.4% (`uniform`
  64^3), +0.7% / +0.6% (`clustered` / `uniform` 128^3).
- CK `satomfx`: −2.9% to +0.8% across all 8 cases (no benefit; within noise).
- CK `gcoop16`: −0.2% to +1.2%.
