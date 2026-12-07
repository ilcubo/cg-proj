# Intel Iris Xe (Linux): P2G ablations (G-cser, G-coop width)

The 2D prototype compared linked serial, contiguous serial and cooperative
gather at several widths (`~/Tmp/mpm_profile/reports/cooperative-bounded/`);
the spec kept G-link and G-coop only, at a fixed width of 32. This run adds
back the two missing comparisons in 3D (method:
[`docs/methods/p2g-strategies.md`](../../methods/p2g-strategies.md) section 6):

- **G-cser** (`gcser`): G-coop's contiguous bins read by one thread per node,
  i.e. G-link with a different bin layout;
- **G-coop width** `W` = 8, 16, 32 (old default, label `gcoop`), 64, 128.

- **Date (UTC):** 2026-12-05T12:16Z
- **Commit:** `fca3d1e` (`feat/p2g-ablations` on `dev` `e20ab9f`; the
  manifest says `e20ab9f` "dirty" because the code under test was committed
  after the run as `fca3d1e`)
- **GPU / driver / OS:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa
  26.3.1-arch1.3 (ANV, Vulkan 1.4.363), Linux 7.3.6-arch1-2
- **Power mode:** `balanced`, on AC
- **Build:** `make release`
- **Protocol:** as the validated run (5 randomized paired blocks, 32 warm-up
  substeps, >= 500 ms GPU time per run); S-atom unsupported on this GPU
- **Raw data:** [`raw/`](raw/), [`manifest.json`](manifest.json), log
  [`run.log`](run.log); tables: [`report.md`](report.md)

```sh
python3 scripts/bench/run_bench.py --binary build/release/ckmpm \
  --out-dir docs/results/2026-12-05-p2g-ablations-iris-xe \
  --blocks 5 --warmup 32 --min-gpu-ms 500 \
  --cases uniform:32 clustered:32 uniform:64 clustered:64 \
  --strategies glink gcser gcoop8 gcoop16 gcoop gcoop64 gcoop128
python3 scripts/bench/report.py --input docs/results/2026-12-05-p2g-ablations-iris-xe \
  --out docs/results/2026-12-05-p2g-ablations-iris-xe/report.md
```

Correctness: `ckmpm --selftest` (debug, validation on, 0 errors) matches
G-link for G-cser and G-coop at W = 8, 32 and 128, both kernels, 1 and 200
steps, within the existing tolerances.

## 1. Bin layout: G-cser vs G-link

`p2g` alone and whole substep (`report.md` sections 4 and 1):

| Case | Kernel | `p2g` speedup | `p2g` + bin passes | substep |
|---|---|---:|---:|---:|
| uniform 32^3 | Q | 1.09x | 0.99x | 0.99x |
| uniform 32^3 | CK | 1.09x | 0.84x | 0.90x |
| clustered 32^3 | Q | 0.83x | 0.79x | 0.81x |
| clustered 32^3 | CK | 0.86x | 0.75x | 0.77x |
| uniform 64^3 | Q | 1.05x | 0.95x | 0.95x |
| uniform 64^3 | CK | 1.05x | 0.79x | 0.89x |
| clustered 64^3 | Q | 0.97x | 0.88x | 0.91x |
| clustered 64^3 | CK | 0.94x | 0.73x | 0.81x |

Contiguous bins make the gather itself 5-9 % faster on uniform layouts and
3-17 % slower on clustered ones, and never pay for the count/scan/fill passes:
G-cser is slower than G-link per substep in all 8 cases (0.77-0.99x). The
2D prototype found the same (contiguous serial was its slowest variant).

## 2. Width sweep (median ms/substep; best per row in bold)

| Case | Kernel | G-link | G-cser | W=8 | W=16 | W=32 | W=64 | W=128 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| uniform 32^3 | Q | **0.628** | 0.632 | 1.113 | 1.041 | 1.000 | 1.416 | 2.414 |
| clustered 32^3 | Q | 1.139 | 1.410 | 0.750 | 0.682 | **0.673** | 0.849 | 1.269 |
| uniform 64^3 | Q | **2.795** | 2.933 | 7.810 | 7.039 | 7.606 | 11.18 | 20.12 |
| clustered 64^3 | Q | **3.065** | 3.381 | 3.784 | 3.434 | 3.599 | 4.942 | 7.816 |
| uniform 32^3 | CK | **0.446** | 0.493 | 0.850 | 0.962 | 1.129 | 1.732 | 3.134 |
| clustered 32^3 | CK | 0.752 | 0.972 | 0.665 | **0.636** | 0.768 | 1.083 | 1.794 |
| uniform 64^3 | CK | **2.245** | 2.528 | 6.760 | 8.483 | 10.13 | 15.89 | 29.48 |
| clustered 64^3 | CK | **2.349** | 2.916 | 3.820 | 3.819 | 4.724 | 7.210 | 12.76 |

IQRs are 0.2-13 % of the median (largest: Q G-link uniform 32^3, 0.079 ms; `report.md` section 1).

- **Best width differs by kernel.** Among G-coop widths, Q is fastest at 32
  (32^3) or 16 (64^3); CK at 8 or 16 everywhere, and 32 is 21-50 % slower than
  CK's best width. W = 64 and 128 are the slowest widths in every case.
  A plausible reason, not measured here: a CK node gathers from at most 8
  bins and a Q node from 27, so CK has fewer particles per node to spread over
  the workgroup, and every width doubling adds a reduction round.
- **Cooperation pays only on clustered 32^3** (G-coop vs G-cser, best width:
  Q 0.673 vs 1.410 ms, CK 0.636 vs 0.972 ms). With the old fixed W = 32, CK's
  G-coop was 2 % slower than G-link there; at W = 16 it is 1.18x faster
  (`p2g` alone 1.59x).
- **G-link is still the fastest strategy in 6 of 8 cases**; G-coop wins only
  on clustered 32^3 for both kernels.

## 3. Effect on the headline (each kernel at its best strategy)

| Case | Q best | CK best | CK saving | before (W = 32 only) |
|---|---|---|---:|---:|
| uniform 32^3 | G-link 0.628 | G-link 0.446 | +28.9 % | same |
| clustered 32^3 | G-coop W=32 0.673 | G-coop W=16 0.636 | **+5.5 %** | -0.3 % (Q G-coop vs CK G-link, this run) |
| uniform 64^3 | G-link 2.795 | G-link 2.245 | +19.7 % | same |
| clustered 64^3 | G-link 3.065 | G-link 2.349 | +23.4 % | same |

The one case where Q had beaten CK (clustered 32^3, -4.3 % in the
[validated run](../2026-12-05-intel-iris-xe-linux-validated/), -0.3 % here)
turns into a 5.5 % CK saving once CK may use its best width. So CK is faster
than Q at matched resolution in all four cases on this GPU.

## Caveats

- The width is chosen on the same runs it is evaluated on (no held-out seed
  or scene, unlike the prototype's protocol); the margins in section 2 are
  far larger than the IQRs, but the clustered 32^3 headline (+5.5 %) is the
  smallest effect and rests on that selection.
- This is a separate run from the validated one, and its G-link savings
  differ from it by up to 2.6 points (uniform 64^3: 19.7 % here, 22.3 %
  there); compare within one run.
- One GPU only. The RTX 3050 was measured later
  ([`../2026-12-06-rtx3050-laptop-windows-ablations/`](../2026-12-06-rtx3050-laptop-windows-ablations/)):
  W = 16 is within 2.5 % of W = 32 for CK there. The Iris Xe result was
  reproduced on the same code as the RTX 3050
  ([`../2026-12-06-intel-iris-xe-linux-rerun/`](../2026-12-06-intel-iris-xe-linux-rerun/)).

## Recheck after the width became compile-time

These runs used G-coop's width as a specialization constant. That
broke the v1.0.0 release selftest on Ubuntu 22.04 (its validation layers
reject the `LocalSizeId` SPIR-V it produces), so each width is now a separate
shader with the same code (`docs/methods/p2g-strategies.md` §1). Spot check on
2026-12-06, release build of `fix/gcoop-width-variants`, CK only, 3 blocks,
same protocol ([`recheck-compile-time-width/`](recheck-compile-time-width/)):

| CK case | G-coop W=16 / G-link (above → recheck) | G-coop W=32 / G-link (above → recheck) |
|---|---:|---:|
| clustered 32^3 | 0.846 → 0.816 | 1.021 → 0.970 |
| uniform 64^3 | 3.78 → 3.89 | 4.51 → 4.55 |

All absolute times, G-link's included (which the change does not touch), were
8-15 % lower in this later session (e.g. G-link uniform 64^3 2.245 → 1.903
ms), so compare ratios: they agree within 5 % and the ordering is unchanged
(W = 16 beats W = 32 and G-link on clustered 32^3; G-link wins uniform
64^3). The tables above stand.
