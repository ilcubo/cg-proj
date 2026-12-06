# Intel Iris Xe (Linux): full rerun with the RTX 3050's simulation code

The whole measurement set the RTX 3050 got
([`../2026-12-06-rtx3050-laptop-windows/`](../2026-12-06-rtx3050-laptop-windows/)),
repeated on the Iris Xe laptop in one session: tests, the 2000-step GPU-vs-CPU
check, main benchmark, 128^3, G-coop width ablation and the 1080p viewer.

The earlier Iris Xe runs (2026-12-05) used older `dev` commits. This one runs
`dev` at `24f5203`, whose simulation code (`shaders/`, `src/sim/`, `src/gpu/`
except `selftest.cpp`) is identical to `v1.0.0`, the binary measured on the
RTX 3050. So the two GPUs are now compared on the same simulation code.

- **Date (UTC):** 2026-12-06T14:07Z–14:33Z
- **Commit:** `24f5203` (`docs/rtx3050-results`, = `dev` `dbb524c` + docs);
  "dirty" in the manifests only because of untracked files
- **GPU / driver:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3
  (ANV, Vulkan 1.4.363)
- **OS / machine:** Linux 7.3.6-arch1-2 x86_64, DMI product name `82EV`, on AC
- **Power mode:** `balanced` when the run started ([`machine/system.txt`](machine/system.txt),
  tests and checks), `performance` for all three benchmarks (their manifests).
  The 2026-12-05 benchmarks ran in `balanced`, which is one reason absolute
  times here are lower.
- **Build:** `make release` (GCC 16.2.1) and `make build` (debug, for the
  validation-on selftest)
- **S-atom:** not supported on this GPU (`shaderBufferFloat32AtomicAdd =
  false`); probed and skipped by `run_bench.py`
- **Protocol:** as every other run (5 randomized paired blocks, 32 warm-up
  substeps, >= 500 ms GPU time per run)
- **Data:** [`bench/`](bench/), [`bench-128/`](bench-128/),
  [`ablations/`](ablations/) (each with `manifest.json`, `raw/`, `report.md`,
  `run.log`), [`viewer.log`](viewer.log), [`checks/`](checks/),
  [`machine/`](machine/), [`progress.log`](progress.log)

Commands: an untracked local script that runs the RTX 3050 runbook's Linux
commands in order (`make build && make release`, `make test`,
`ckmpm --selftest` debug and release, `ckmpm --run --kernel {q,ck} --steps 2000
--check-every 50`, then `run_bench.py` with the runbook's case and strategy
lists, the six viewer runs, and `report.py` on each folder).

## Correctness

- `make test`: passed. Selftest: PASS in debug (validation and sync validation
  on, 0 errors) and release.
- GPU vs CPU, `block`, 2000 steps, checked every 50: PASS for both kernels, no
  violation. At step 2000: Q pos 1.3e-4, vel 5.3e-4, F 8.8e-4; CK pos 1.5e-5,
  vel 2.1e-4, F 1.2e-4.

## Benchmark

Median ms/substep, n = 5. IQRs are larger than on the RTX 3050: up to 11.5 %
of the median (`uniform@64` Q G-link, 0.29 ms), so differences under ~10 %
between single cells are not resolved.

| Case | G-link Q | G-link CK | **G-link Q/CK** | G-coop Q | G-coop CK | G-coop Q/CK |
|---|---:|---:|---:|---:|---:|---:|
| `block@32` | 0.296 | 0.219 | **1.347** | 0.393 | 0.506 | 0.777 |
| `uniform@32` | 0.547 | 0.403 | **1.355** | 0.937 | 1.018 | 0.920 |
| `clustered@32` | 1.053 | 0.719 | **1.464** | 0.624 | 0.721 | 0.866 |
| `jelly@32` | 0.215 | 0.179 | 1.203 | 0.333 | 0.461 | 0.722 |
| `uniform@64` | 2.549 | 2.004 | 1.272 | 7.015 | 9.428 | 0.744 |
| `clustered@64` | 2.844 | 2.228 | 1.276 | 3.245 | 4.374 | 0.742 |
| `uniform@128` | 15.366 | 14.594 | 1.053 | 57.230 | 78.773 | 0.727 |
| `clustered@128` | 13.586 | 12.077 | 1.125 | 20.891 | 30.446 | 0.686 |

1. **Minimum (CK >= 10 % lower at 64^3): met** with G-link, 21.4 %
   (`uniform`) and 21.7 % (`clustered`); the 2026-12-05 run had 22.3 % and
   23.4 %. Not met with G-coop (W = 32), where CK is slower everywhere.
2. **Stretch (>= 1.3x, same strategy):** met on 3 cases, all at 32^3
   (1.347–1.464x); both 64^3 cases are 1.27x (2026-12-05: 1.287x and
   1.306x, inside this run's noise).
3. **128^3:** CK saves 5.0 % (`uniform`) and 11.1 % (`clustered`), against
   5.5 % and 13.6 % on 2026-12-05.
4. **`clustered@32` is still the one case Q wins** when each kernel uses its
   best strategy in this run (Q G-coop 0.624 vs CK G-link 0.719 ms, CK
   15.2 % slower). With CK allowed its best G-coop width (ablation below), CK
   wins it by 3.4 %.
5. **Where the time goes (G-link, pass timers):** `p2g` is 55–91 % of a
   substep; CK's `p2g` takes 0.60–0.71x Q's, its `clear` and `grid_update`
   1.9–3.0x Q's.

## G-coop width ablation

Median ms/substep; best G-coop width in bold.

| Case | Kernel | G-link | G-cser | W=8 | W=16 | W=32 | W=64 | W=128 |
|---|---|---:|---:|---:|---:|---:|---:|---:|
| uniform 32^3 | Q | 0.562 | 0.582 | 1.032 | 0.971 | **0.941** | 1.321 | 2.261 |
| uniform 32^3 | CK | 0.399 | 0.449 | **0.786** | 0.903 | 1.055 | 1.614 | 2.910 |
| clustered 32^3 | Q | 1.078 | 1.355 | 0.706 | **0.625** | 0.629 | 0.781 | 1.168 |
| clustered 32^3 | CK | 0.719 | 0.898 | 0.637 | **0.604** | 0.719 | 1.003 | 1.662 |
| uniform 64^3 | Q | 2.565 | 2.641 | 7.313 | **6.624** | 7.006 | 10.454 | 18.832 |
| uniform 64^3 | CK | 2.053 | 2.364 | **6.241** | 7.912 | 9.402 | 14.665 | 27.197 |
| clustered 64^3 | Q | 2.852 | 3.121 | 3.549 | **3.230** | 3.356 | 4.589 | 7.333 |
| clustered 64^3 | CK | 2.188 | 2.752 | **3.608** | 3.623 | 4.418 | 6.541 | 11.758 |

- **Reproduces the 2026-12-05 ablation:** CK's best width is 8 or 16 in every
  case, and W = 32 is 19–51 % slower than it (0.719 vs 0.604 ms on
  `clustered@32`); Q's best is 16 or 32, within 0.6–5.8 % of each other.
  W = 64 and 128 are the slowest everywhere.
- **G-link is the fastest strategy in 6 of 8 cases**; G-coop W = 16 wins
  `clustered@32` for both kernels. Headline there: Q 0.625 vs CK 0.604 ms,
  CK **+3.4 %** (2026-12-05: +5.5 %).

## Viewer at 1080p (64^3, G-link, 50 Hz monitor, FIFO)

| Scene (particles) | Kernel | Simulation / frame (ms) | Points (ms) | Frame interval (ms) | fps |
|---|---|---:|---:|---:|---:|
| uniform (65,536) | Q | 21.95 | 0.394 | 22.57 | 44.3 |
| uniform (65,536) | CK | 17.42 | 0.384 | 20.14 | 49.7 |
| clustered (65,536) | Q | 25.18 | 1.141 | 26.43 | 37.8 |
| clustered (65,536) | CK | 19.58 | 1.212 | 21.02 | 47.6 |
| jelly (32,768) | Q | 9.89 | 0.163 | 19.95 | 50.1 (vsync) |
| jelly (32,768) | CK | 9.15 | 0.162 | 19.82 | 50.5 (vsync) |

Swapchain 1920x1080 in all 6 runs, 0 validation errors. Within 3.1 fps of
the 2026-12-05 viewer run on every row; >= 30 fps met for both kernels.

## Same code, both GPUs (64^3, G-link, same strategy)

| Case | Iris Xe Q/CK (this run) | RTX 3050 Q/CK | Iris Xe CK ms | RTX 3050 CK ms |
|---|---:|---:|---:|---:|
| `uniform@64` | 1.272 | 1.227 | 2.004 | 0.990 |
| `clustered@64` | 1.276 | 1.471 | 2.228 | 1.413 |
| `uniform@128` | 1.053 | 0.973 | 14.594 | 6.440 |
| `clustered@128` | 1.125 | 1.213 | 12.077 | 7.206 |

The machines still differ in OS, driver and background load; compare the
ratios, not the absolute times.
