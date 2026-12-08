# RTX 3050 Laptop (Windows): P2G strategy and kernel benchmark

> **Superseded (timings):** grid placement bias — see
> [`2026-12-08-rtx3050-laptop-windows-final`](../2026-12-08-rtx3050-laptop-windows-final/)
> and [`docs/methods/gpu-memory.md`](../../methods/gpu-memory.md). Correctness
> checks (selftest, GPU vs CPU) remain valid.

The second target GPU of the spec, measured with the same protocol as the
Intel Iris Xe run
([`../2026-12-05-intel-iris-xe-linux-validated/`](../2026-12-05-intel-iris-xe-linux-validated/)).
Run by a teammate's Claude Code agent following the RTX 3050 runbook (not in
the repo); 128^3 and the G-coop width ablation are in
[`../2026-12-06-rtx3050-laptop-windows-128/`](../2026-12-06-rtx3050-laptop-windows-128/)
and [`../2026-12-06-rtx3050-laptop-windows-ablations/`](../2026-12-06-rtx3050-laptop-windows-ablations/),
the viewer in [`../2026-12-05-viewer-1080p/`](../2026-12-05-viewer-1080p/).

- **Status:** validated physics (selftest and the 2000-step GPU-vs-CPU check
  pass on this GPU, below)
- **Date (UTC):** 2026-12-06T09:22Z–10:15Z (all steps; the laptop clock is UTC+7)
- **Binary:** release `v1.0.0` (`ckmpm-1.0.0-windows-x64.zip`, commit
  `1f63fcc`); the manifest says "dirty" because the release archive and the
  output folder were untracked in the clone
- **GPU:** NVIDIA GeForce RTX 3050 Laptop GPU (4 GiB), alongside Intel UHD
  Graphics; selected with `--adapter 3050`
- **Driver:** NVIDIA 610.91 (Vulkan 1.4.341)
- **OS:** Windows 11 Home Single Language 10.0.26300
- **Machine:** ASUS TUF Gaming F15 FX506HCB
- **Power mode:** on AC, Windows power scheme "Turbo"; the Windows
  performance slider and the Armoury Crate mode were **not verified**, and
  Chrome, Edge, Discord, STM32CubeIDE, Steam and the NVIDIA overlay were open
  ([`machine/notes.txt`](machine/notes.txt), [`machine/nvidia-smi.txt`](machine/nvidia-smi.txt))
- **S-atom:** supported (`shaderBufferFloat32AtomicAdd = true`), so all three
  strategies ran
- **Protocol:** 5 randomized paired blocks, 32 warm-up substeps, steps
  calibrated per case to >= 500 ms GPU time; timing runs with
  `--no-pass-timers`, separate runs with pass timers for the breakdown
- **Raw data:** [`raw/`](raw/), [`manifest.json`](manifest.json), log
  [`run.log`](run.log); tables: [`report.md`](report.md); machine info:
  [`machine/`](machine/); test logs: [`checks/`](checks/)

## Commands

```powershell
# from the cg-proj clone, $BIN = ckmpm-1.0.0-windows-x64\bin\ckmpm.exe
& $BIN --selftest --adapter 3050
foreach ($k in 'q','ck') { & $BIN --run --adapter 3050 --kernel $k --steps 2000 --check-every 50 }
python scripts/bench/run_bench.py --binary $BIN --adapter 3050 --out-dir rtx3050-windows/bench `
  --blocks 5 --warmup 32 --min-gpu-ms 500 `
  --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64
```

The report was generated here with
`python3 scripts/bench/report.py --input <this dir> --out <this dir>/report.md`.

## Correctness on this GPU

- **Selftest** ([`checks/selftest.txt`](checks/selftest.txt)): PASS, every
  check for both kernels and every strategy (G-coop 8/32/128, G-cser, S-atom),
  exit 0. Release binary, so validation layers off.
- **GPU vs CPU reference, `block`, 2000 steps, checked every 50**
  ([`checks/check-q.txt`](checks/check-q.txt), [`checks/check-ck.txt`](checks/check-ck.txt)):
  PASS for both kernels, no violation. At step 2000: Q pos 2.6e-5, vel
  1.3e-4, F 1.8e-4; CK pos 7.6e-6, vel 1.9e-4, F 5.7e-5.
- **Unit tests** ([`checks/ctest.txt`](checks/ctest.txt)): 1/1 passed. Built
  locally with MSVC 14.51 (VS 2026 Build Tools) + Ninja, Debug, not the
  `debug` preset.

## Findings

Median ms/substep, n = 5 per configuration, IQR <= 0.047 ms.

1. **CK vs Q with the same strategy (spec §9 metric).** Q / CK, above 1 means
   CK is faster:

   | Case | G-link | S-atom | G-coop (W = 32) |
   |---|---:|---:|---:|
   | `block@32` | 1.218 | 1.189 | 0.592 |
   | `uniform@32` | 1.257 | **1.442** | 0.653 |
   | `clustered@32` | **1.819** | **1.395** | 0.672 |
   | `jelly@32` | **1.389** | 1.082 | 0.568 |
   | `uniform@64` | 1.227 | **1.306** | 0.648 |
   | `clustered@64` | **1.471** | 1.298 | 0.585 |
   | `uniform@128` | 0.973 | 1.194 | 0.656 |
   | `clustered@128` | 1.213 | 1.140 | 0.548 |

   - **Minimum (>= 10 % lower at 64^3): met** with G-link (18.5 % `uniform`,
     32.0 % `clustered`) and S-atom (23.4 %, 23.0 %); not with G-coop, where
     CK is slower everywhere, as on Iris Xe.
   - **Stretch (>= 1.3x): met on this GPU** on 6 of 16 G-link/S-atom cases
     (1.306–1.819x), including both 64^3 scenes.
   - 128^3 rows are from the 128^3 run; there CK gains less, and on
     `uniform@128` G-link it is 2.7 % slower (see that README).
2. **Each kernel at its best strategy:** CK is faster on all 6 cases:
   `block@32` +15.9 %, `uniform@32` +30.6 %, `clustered@32` +10.1 % (Q
   G-coop vs CK S-atom), `jelly@32` +7.6 %, `uniform@64` **+18.5 %** (G-link
   both, 1.215 -> 0.990 ms), `clustered@64` **+23.0 %** (S-atom both,
   0.842 -> 0.649 ms).
3. **S-atom is the fastest strategy in 8 of 12 kernel/case pairs** (G-link
   on `uniform@64` both kernels, G-coop on `clustered@32` Q). It helps most
   where particles are dense: `clustered@64` `p2g` 2.89x (Q) and 2.99x (CK)
   faster than G-link. On `uniform@64` it is 0.49–0.55x of G-link on `p2g`
   (contended float atomics on every node).
4. **G-coop wins only on `clustered@32` Q** (`p2g` 2.85x G-link, 0.247 vs
   0.588 ms whole substep); for CK it is 0.14–0.90x of G-link on `p2g`
   everywhere. Best widths: [ablations](../2026-12-06-rtx3050-laptop-windows-ablations/).
5. **Where the time goes (G-link, pass timers):** `p2g` is 57–92 % of a
   substep. CK's `p2g` takes 0.51–0.76x Q's time, while its `clear` and
   `grid_update` take 2.0–2.4x and 2.0–3.3x Q's (two grids).
6. **Spec §9 criteria (this device, from `report.md` §6):** best P2G strategy
   >= 1.2x faster `p2g` than G-link on >= 1 scene: **met** (2.99x,
   `clustered@64` CK S-atom). CK >= 10 % lower at 64^3: **met**.

## Compared with Iris Xe (same simulation code)

The Iris Xe rerun
([`../2026-12-06-intel-iris-xe-linux-rerun/`](../2026-12-06-intel-iris-xe-linux-rerun/))
uses simulation code identical to `v1.0.0`. Q / CK with G-link:

| Case | Iris Xe | RTX 3050 | CK ms/substep, Iris Xe -> RTX 3050 |
|---|---:|---:|---:|
| `uniform@64` | 1.272 | 1.227 | 2.004 -> 0.990 |
| `clustered@64` | 1.276 | 1.471 | 2.228 -> 1.413 |
| `uniform@128` | 1.053 | 0.973 | 14.594 -> 6.440 |
| `clustered@128` | 1.125 | 1.213 | 12.077 -> 7.206 |

CK's saving at 64^3 is similar on both GPUs (18–32 % here, 21–22 % on
Iris Xe). The machines differ in OS, driver and background load, so compare
ratios within a device, not absolute times across devices.

## Caveats

- Power mode was set to the "Turbo" scheme but not verified, and desktop
  applications were left open; IQRs are small (largest 0.047 ms, 7 % of
  `clustered@64` CK S-atom), so background load did not dominate.
- The selector (`--strategy select`, PR #25) is not in `v1.0.0`, so it was not
  measured on this GPU.
