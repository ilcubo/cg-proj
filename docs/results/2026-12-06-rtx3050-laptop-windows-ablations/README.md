# RTX 3050 Laptop (Windows): P2G ablations (G-cser, G-coop width)

> **Superseded (timings):** grid placement bias — see
> [`2026-12-08-rtx3050-laptop-windows-final`](../2026-12-08-rtx3050-laptop-windows-final/)
> and [`docs/methods/gpu-memory.md`](../../methods/gpu-memory.md).

The Iris Xe ablation
([`../2026-12-05-p2g-ablations-iris-xe/`](../2026-12-05-p2g-ablations-iris-xe/))
repeated on the RTX 3050, plus S-atom, which Iris Xe lacks. It answers the
question the default-width decision was deferred on
([`docs/methods/p2g-strategies.md`](../../methods/p2g-strategies.md) §6):
does this GPU also prefer narrower G-coop widths for CK?

- **Date (UTC):** 2026-12-06T09:49Z–10:14Z
- **Binary:** release `v1.0.0` (commit `1f63fcc`; G-coop widths are separate
  compile-time shaders in this version)
- **Machine, driver, power mode, correctness checks:**
  [`../2026-12-06-rtx3050-laptop-windows/`](../2026-12-06-rtx3050-laptop-windows/)
- **Protocol:** 5 randomized paired blocks, 32 warm-up substeps, >= 500 ms GPU
  time per run
- **Raw data:** [`raw/`](raw/), [`manifest.json`](manifest.json), log
  [`run.log`](run.log); tables: [`report.md`](report.md)

```powershell
python scripts/bench/run_bench.py --binary $BIN --adapter 3050 --out-dir rtx3050-windows/ablations `
  --blocks 5 --warmup 32 --min-gpu-ms 500 `
  --cases uniform:32 clustered:32 uniform:64 clustered:64 `
  --strategies glink gcser gcoop8 gcoop16 gcoop gcoop64 gcoop128 satom
```

## Results

Median ms/substep, n = 5 (`report.md` §1); best G-coop width in bold.

| Case | Kernel | G-link | G-cser | W=8 | W=16 | W=32 | W=64 | W=128 | S-atom |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| uniform 32^3 | Q | 0.206 | 0.211 | 0.609 | 0.467 | **0.389** | 0.442 | 0.544 | 0.203 |
| uniform 32^3 | CK | 0.164 | 0.194 | 0.602 | **0.585** | 0.594 | 0.665 | 0.842 | 0.152 |
| clustered 32^3 | Q | 0.587 | 0.644 | 0.396 | 0.287 | **0.245** | 0.260 | 0.280 | 0.285 |
| clustered 32^3 | CK | 0.317 | 0.487 | 0.424 | **0.380** | 0.384 | 0.423 | 0.478 | 0.205 |
| uniform 64^3 | Q | 1.208 | 1.178 | 4.615 | 3.500 | **3.282** | 3.719 | 4.642 | 1.976 |
| uniform 64^3 | CK | 0.992 | 1.111 | **4.816** | 4.950 | 5.048 | 5.828 | 7.362 | 1.492 |
| clustered 64^3 | Q | 2.081 | 2.168 | 2.468 | 1.739 | **1.436** | 1.521 | 1.779 | 0.837 |
| clustered 64^3 | CK | 1.414 | 1.813 | 2.598 | 2.499 | **2.440** | 2.762 | 3.202 | 0.608 |

## Findings

1. **G-coop width: this GPU barely cares for CK.** Q is fastest at W = 32 in
   all 4 cases (as on Iris Xe at 32^3). CK's best width is 16, 16, 8 and 32,
   but W = 16 is within 2.5 % of W = 32 in every case (0.981–1.024x), while on Iris Xe
   W = 32 was 21–50 % slower than CK's best width. W = 64 and 128 are again the slowest.
2. **Bin layout (G-cser vs G-link):** contiguous bins do not help on this GPU
   except `uniform@64` Q (1.178 vs 1.208 ms, 2.4 %); CK G-cser is 1.12–1.54x
   slower than G-link.
3. **Cooperation (G-coop best width vs G-cser)** pays on `clustered`: Q 2.63x
   (32^3) and 1.51x (64^3), CK 1.28x (32^3); on `clustered@64` CK and on
   `uniform` it loses.
4. **Best strategy per case:** S-atom in 5 of 8 (`uniform@32` both,
   `clustered@32` CK, `clustered@64` both), G-coop W = 32 on `clustered@32` Q,
   G-cser on `uniform@64` Q, G-link on `uniform@64` CK. G-coop is never the
   best CK strategy here, so its width does not change any CK headline.
5. **Headline with every strategy allowed (this run):** CK faster in all 4
   cases: `uniform@32` +25.1 % (1.336x), `clustered@32` +16.1 % (1.192x),
   `uniform@64` +15.8 % (1.187x), `clustered@64` +27.4 % (1.377x).

## Default width

The deferred decision
([`docs/methods/p2g-strategies.md`](../../methods/p2g-strategies.md) §6) said
to switch CK's default to a narrower width only if the RTX 3050 also prefers
it. It does, but only by 1–2 % at W = 16 (and W = 16 is 2.4 % slower on
`clustered@64`), while on Iris Xe W = 32 is 21–50 % slower than CK's
best width (8 or 16). So a per-kernel
default (CK 16, Q 32) would help Iris Xe a lot and change the RTX 3050 by at
most ±2.5 %. The change was made afterwards (PR #27, 2026-12-06): CK now
defaults to W = 16, Q to 32; benchmark label `gcoop` still means W = 32.

## Caveats

- Separate session from the main RTX 3050 run; G-link medians agree within
  1 % (`uniform@64` Q 1.208 here vs 1.215 there), but compare within one run.
- Widths are chosen on the same runs they are evaluated on.
