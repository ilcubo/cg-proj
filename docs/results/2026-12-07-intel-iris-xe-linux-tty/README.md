# Intel Iris Xe (Linux): controlled rerun from a text console, with the selector

The full Iris Xe measurement set run once more under the most controlled
conditions this laptop allows: booted to a text console (`/dev/tty1`), no
graphical session, no user applications, nobody at the machine. Same steps as
the [2026-12-06 rerun](../2026-12-06-intel-iris-xe-linux-rerun/), plus the
init-time strategy selector (`--strategy select`), which is in `dev` since
PR #25. It is the first Iris run of the per-kernel G-coop default width (PR
#27); the benchmark itself pins plain `gcoop` to W = 32, so its columns mean
the same as in earlier runs.

- **Date (UTC):** 2026-12-06T19:27Z–19:59Z (02:27–02:59 local)
- **Commit:** `bcf5c20` (`dev`); "dirty" in the manifests only because of
  untracked files
- **GPU / driver:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3
  (ANV, Vulkan 1.4.363)
- **OS / machine:** Linux 7.3.6-arch1-2 x86_64, DMI product name `82EV`, on AC
- **Environment** ([`machine/system.txt`](machine/system.txt)): `/dev/tty1`,
  `WAYLAND_DISPLAY` and `DISPLAY` empty; power profile `performance` (CPU
  governor `powersave`, the `intel_pstate` default); top CPU users at the
  start were `systemd`, `fish`, `tailscaled` at <= 0.4 %. Load average 3.85
  at the start came from the build step just before.
- **Build:** `make build` (debug, for the validation-on selftest) and
  `make release` (GCC 16.2.1)
- **S-atom:** not supported (`shaderBufferFloat32AtomicAdd = false`); probed
  and skipped by `run_bench.py`
- **Protocol:** as every other run (5 randomized paired blocks, 32 warm-up
  substeps, >= 500 ms GPU time per run, `--no-pass-timers` for timing)
- **Data:** [`bench/`](bench/), [`bench-128/`](bench-128/),
  [`ablations/`](ablations/), [`select/`](select/) (each with
  `manifest.json`, `raw/`, `report.md`, `run.log`), [`checks/`](checks/),
  [`machine/`](machine/), [`progress.log`](progress.log)
- **Not in this run:** the viewer (no display on a text console). The
  1080p viewer numbers stay those of the
  [2026-12-06 rerun](../2026-12-06-intel-iris-xe-linux-rerun/) (37.8–50.5 fps).

Commands: an untracked local script that runs, in order, `make build && make
release`, `make test`, `ckmpm --selftest` (debug and release), `ckmpm --run
--kernel {q,ck} --steps 2000 --check-every 50`, then `run_bench.py` four times:

```sh
BENCH="python3 scripts/bench/run_bench.py --binary build/release/ckmpm --blocks 5 --warmup 32 --min-gpu-ms 500"
$BENCH --out-dir bench     --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64
$BENCH --out-dir bench-128 --cases uniform:128 clustered:128
$BENCH --out-dir ablations --cases uniform:32 clustered:32 uniform:64 clustered:64 \
  --strategies glink gcser gcoop8 gcoop16 gcoop gcoop64 gcoop128
$BENCH --out-dir select    --cases uniform:32 clustered:32 uniform:64 clustered:64 \
  --strategies glink gcoop16 gcoop select
```

and `scripts/bench/report.py` on each folder.

## Correctness

- `make test`: 1/1 passed. Selftest: PASS in debug (validation and sync
  validation on, 0 errors) and release.
- GPU vs CPU, `block`, 2000 steps, checked every 50: PASS for both kernels, no
  violation, 0 validation errors. At step 2000: Q pos 5.4e-5, vel 2.2e-4,
  F 3.7e-4; CK pos 1.8e-5, vel 2.3e-4, F 1.4e-4.

## The text console changes nothing measurable

Every configuration of `bench`, `bench-128` and `ablations` was also measured
in the 2026-12-06 rerun (graphical session, same commit for all simulation
code). Median ms/substep here vs there:

| Set | Configurations | Median abs. difference | Range |
|---|---:|---:|---:|
| `bench` | 24 | 0.7 % | -2.7 % to +2.9 % |
| `bench-128` | 8 | 0.3 % | -0.8 % to +0.1 % |
| `ablations` | 56 | 0.4 % | -0.8 % to +4.1 % |

All within each run's own spread between blocks (IQR up to 9.3 % of the
median here, `uniform@64` CK G-link). So the desktop session did not bias the
earlier Iris numbers, and the conclusions of the 2026-12-06 rerun stand.

## Benchmark

Median ms/substep, n = 5. G-coop is W = 32 for both kernels.

| Case | G-link Q | G-link CK | **G-link Q/CK** | G-coop Q | G-coop CK | G-coop Q/CK |
|---|---:|---:|---:|---:|---:|---:|
| `block@32` | 0.292 | 0.221 | **1.322** | 0.384 | 0.506 | 0.760 |
| `uniform@32` | 0.553 | 0.401 | **1.378** | 0.935 | 1.045 | 0.895 |
| `clustered@32` | 1.057 | 0.718 | **1.472** | 0.632 | 0.715 | 0.884 |
| `jelly@32` | 0.215 | 0.174 | 1.236 | 0.334 | 0.462 | 0.723 |
| `uniform@64` | 2.547 | 2.028 | 1.256 | 7.018 | 9.423 | 0.745 |
| `clustered@64` | 2.810 | 2.234 | 1.258 | 3.338 | 4.427 | 0.754 |
| `uniform@128` | 15.293 | 14.508 | 1.054 | 57.255 | 78.877 | 0.726 |
| `clustered@128` | 13.515 | 11.982 | 1.128 | 20.901 | 30.451 | 0.686 |

1. **Minimum (CK >= 10 % lower at 64^3): met** with G-link, 20.4 %
   (`uniform`) and 20.5 % (`clustered`); 2026-12-06 rerun: 21.4 % and
   21.7 %.
2. **Stretch (>= 1.3x, same strategy):** met on 3 cases, all at 32^3
   (1.322–1.472x); both 64^3 cases are 1.26x.
3. **128^3:** CK saves 5.1 % (`uniform`) and 11.3 % (`clustered`).
4. **`clustered@32` with W = 32:** Q G-coop 0.632 vs CK's best fixed
   (G-coop 0.715, G-link 0.718), CK 13 % slower. With CK's default width 16
   it is the other way round (ablation and selector below).
5. **Where the time goes (G-link, pass timers, [`bench/report.md`](bench/report.md)
   §5):** `p2g` is 55–91 % of a substep; CK's `p2g` takes 0.60–0.69x Q's, its
   `clear` 2.0–3.1x and `grid_update` 2.0–2.6x Q's (two grids).

## G-coop width ablation

Median ms/substep; best G-coop width in bold.

| Case | Kernel | G-link | G-cser | W=8 | W=16 | W=32 | W=64 | W=128 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| uniform 32^3 | Q | 0.565 | 0.580 | 1.033 | 0.975 | **0.941** | 1.326 | 2.276 |
| uniform 32^3 | CK | 0.400 | 0.446 | **0.782** | 0.911 | 1.057 | 1.620 | 2.932 |
| clustered 32^3 | Q | 1.075 | 1.347 | 0.706 | **0.625** | 0.628 | 0.778 | 1.168 |
| clustered 32^3 | CK | 0.718 | 0.898 | 0.632 | **0.599** | 0.721 | 1.003 | 1.669 |
| uniform 64^3 | Q | 2.556 | 2.661 | 7.316 | **6.669** | 7.018 | 10.517 | 18.796 |
| uniform 64^3 | CK | 2.048 | 2.382 | **6.288** | 7.976 | 9.454 | 14.791 | 27.147 |
| clustered 64^3 | Q | 2.855 | 3.104 | 3.555 | **3.229** | 3.341 | 4.622 | 7.412 |
| clustered 64^3 | CK | 2.170 | 2.749 | **3.590** | 3.602 | 4.410 | 6.808 | 11.842 |

- Same pattern as both earlier Iris ablations: CK's best width is 8 or 16, and
  W = 32 is 20–50 % slower than it; Q's best is 16 or 32, W = 32 within
  0–5.2 % of the best. This supports the per-kernel default (CK 16, Q 32).
- G-link is the fastest strategy in 6 of 8 cases; G-coop W = 16 wins
  `clustered@32` for both kernels: Q 0.625 vs CK 0.599 ms, CK **+4.2 %**.

## Strategy selector

Candidates on this GPU: G-link, G-coop 16, G-coop 32. Median ms/substep
(n = 5); "Overhead" is the selection's median cost per run (GPU time of its
warm-up and probe substeps / wall time including creating the candidates'
simulators); "Break-even" is the run length at which that overhead is 5 % of
the run at the best fixed strategy's speed, overhead / (0.05 x best ms).

| Case | Kernel | Best fixed | Best ms | Picked (5 runs) | Selector ms | Selector / best | Overhead GPU / wall (ms) | Break-even, GPU (substeps) | Break-even, wall (substeps) |
|---|---|---|---:|---|---:|---:|---:|---:|---:|
| `uniform@32` | Q | G-link | 0.5737 | G-link x5 | 0.5752 | 1.003 | 129 / 163 | 4,497 | 5,691 |
| `uniform@32` | CK | G-link | 0.3970 | G-link x5 | 0.3915 | 0.986 | 128 / 162 | 6,452 | 8,177 |
| `clustered@32` | Q | G-coop 16 | 0.6097 | G-coop 16 x5 | 0.6119 | 1.004 | 139 / 172 | 4,575 | 5,643 |
| `clustered@32` | CK | G-coop 16 | 0.6041 | G-coop 16 x5 | 0.5991 | 0.992 | 151 / 186 | 5,005 | 6,154 |
| `uniform@64` | Q | G-link | 2.5381 | G-link x5 | 2.5959 | 1.023 | 270 / 327 | 2,126 | 2,579 |
| `uniform@64` | CK | G-link | 2.0777 | G-link x5 | 2.1134 | 1.017 | 291 / 351 | 2,804 | 3,377 |
| `clustered@64` | Q | G-link | 2.8100 | G-link x5 | 2.8979 | 1.031 | 331 / 391 | 2,359 | 2,784 |
| `clustered@64` | CK | G-link | 2.2051 | G-link x5 | 2.2800 | 1.034 | 223 / 281 | 2,021 | 2,544 |

1. **The choice is right in all 40 runs** (8 cases x 5), as in the
   [2026-12-06 selector run](../2026-12-06-strategy-select-iris-xe/)
   (60 of 60). Once chosen, it runs at 0.986–1.034x the best fixed strategy.
2. **Stretch (within 5 % of best fixed, incl. overhead): met only for long
   runs**, as before: >= 2,021–6,452 substeps counting the GPU overhead,
   >= 2,544–8,177 counting wall time. The benchmark's own ~0.5 s runs are
   too short for it.

## Same code, both GPUs (G-link, same strategy)

| Case | Iris Xe Q/CK (this run) | RTX 3050 Q/CK | Iris Xe CK ms | RTX 3050 CK ms |
|---|---:|---:|---:|---:|
| `uniform@64` | 1.256 | 1.227 | 2.028 | 0.990 |
| `clustered@64` | 1.258 | 1.471 | 2.234 | 1.413 |
| `uniform@128` | 1.054 | 0.973 | 14.508 | 6.440 |
| `clustered@128` | 1.128 | 1.213 | 11.982 | 7.206 |

RTX 3050 numbers: [`../2026-12-06-rtx3050-laptop-windows/`](../2026-12-06-rtx3050-laptop-windows/)
and [`-128/`](../2026-12-06-rtx3050-laptop-windows-128/) (`v1.0.0`, whose
simulation code matches this commit's except the selector and the G-coop
default width, neither used by the fixed-strategy benchmark). The machines
differ in OS, driver and background load; compare ratios, not absolute times.
