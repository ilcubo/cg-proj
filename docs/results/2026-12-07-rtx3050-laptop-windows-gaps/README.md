# RTX 3050 Laptop (Windows): validation, every-step beam check, selector, viewer

> **Superseded (selector and timings):** grid placement bias — see
> [`2026-12-08-rtx3050-laptop-windows-final`](../2026-12-08-rtx3050-laptop-windows-final/)
> and [`docs/methods/gpu-memory.md`](../../methods/gpu-memory.md). Correctness
> checks (validation layers, ctest, selftest, GPU-vs-CPU beam checks) remain
> valid; viewer fps were measured before the grid-placement fix and are
> conservative lower bounds.

Closes the RTX 3050 gaps left by the
[2026-12-06 run](../2026-12-06-rtx3050-laptop-windows/): debug runs with the
validation layers on, the GPU-vs-CPU beam check at every step, the init-time
strategy selector, and the viewer with S-atom and with 262,144 particles. Run
by a teammate on their laptop with a local PowerShell script (not in the repo)
that builds both presets and runs each step in turn.

- **Date (UTC):** 2026-12-07T07:00Z–07:30Z
- **Commit:** `b028fc8` (`dev`); "dirty" in the manifest only because of
  untracked files. The simulation code is the same as at `v1.0.0` plus the
  selector and the per-kernel G-coop default width (PRs #25, #27).
- **GPU / driver:** NVIDIA GeForce RTX 3050 Laptop GPU (4 GB), NVIDIA 610.91
  (Vulkan 1.4.341)
- **OS / machine:** Windows 11 Home (10.0.26300), ASUS TUF Gaming F15
  FX506HCB, on AC, power scheme "Turbo", 144 Hz display
  ([`machine/system.txt`](machine/system.txt)). Chrome and Discord were open,
  so this is less controlled than the Iris Xe text-console run.
- **Build:** MSVC 14.51, presets `debug` (validation and sync-validation runs)
  and `release` (everything else); [`build.txt`](build.txt)
- **S-atom:** supported (`shaderBufferFloat32AtomicAdd`), probe in
  [`satom-probe.txt`](satom-probe.txt)
- **Step summary:** [`summary.txt`](summary.txt): every step OK, 30 minutes in
  total

## Validation layers (debug build)

[`validation/`](validation/): 0 validation errors in all 16 runs, with
synchronization validation on.
- `--selftest --require-validation`: PASS, both with the default shader choice
  and the shader heuristic.
- `--run`, `clustered@32`, 64 substeps, Q and CK x G-link, G-cser, G-coop,
  S-atom and `select`: 10 runs.
- Viewer (`--exercise-window`, 120 frames), Q and CK x G-link and S-atom: 4
  runs.

This replaces the README's "the RTX 3050 ran the release build, layers off".

## GPU vs CPU

- [`checks/`](checks/): `make test` equivalent (ctest 1/1), release selftest
  PASS; `block`, 2000 steps, checked every 50: PASS for both kernels, no
  violation. At step 2000: Q pos 3.6e-5, vel 1.6e-4, F 2.4e-4; CK pos 1.1e-5,
  vel 2.0e-4, F 6.4e-5.
- [`beam/`](beam/): `cantilever` and `cantilever-small` at 32^3 and 64^3, Q and
  CK, 500 steps, compared with `CpuReference` **at every step**: PASS in all 8
  runs (4,000 checkpoints), no violation. Largest error over all steps:

| Scene | Cells | Kernel | pos | vel | F |
|---|---:|---|---:|---:|---:|
| `cantilever` | 32 | Q | 5.1e-7 | 5.7e-6 | 2.6e-6 |
| `cantilever` | 32 | CK | 2.2e-6 | 3.5e-4 | 4.4e-5 |
| `cantilever` | 64 | Q | 7.3e-7 | 4.5e-6 | 2.9e-6 |
| `cantilever` | 64 | CK | 4.9e-7 | 4.4e-6 | 5.7e-6 |
| `cantilever-small` | 32 | Q | 1.8e-6 | 1.8e-4 | 2.3e-6 |
| `cantilever-small` | 32 | CK | 1.6e-6 | 1.9e-4 | 2.1e-6 |
| `cantilever-small` | 64 | Q | 2.1e-6 | 5.1e-4 | 3.1e-6 |
| `cantilever-small` | 64 | CK | 1.9e-6 | 5.4e-4 | 2.7e-6 |

## Strategy selector

[`select/`](select/) (`manifest.json`, `raw/`, [`report.md`](select/report.md),
log in [`select.log`](select.log)), same protocol as every benchmark (5
randomized paired blocks, 32 warm-up substeps, >= 500 ms GPU time per run,
`--no-pass-timers`):

```sh
python scripts/bench/run_bench.py --binary build/release/ckmpm.exe --adapter 3050 \
  --blocks 5 --warmup 32 --min-gpu-ms 500 \
  --cases block:32 uniform:32 clustered:32 jelly:32 uniform:64 clustered:64 \
  --strategies glink gcoop16 gcoop satom select
```

Candidates on this GPU: G-link, G-coop 16, G-coop 32, S-atom. Columns as in
the [Iris Xe selector table](../2026-12-07-intel-iris-xe-linux-tty/#strategy-selector):
"Overhead" is the selection's median cost per run (GPU time of its probes /
wall time including creating the candidates); "Break-even" is the run length
at which that overhead is 5 % of the run at the best fixed strategy's speed,
overhead / (0.05 x best ms).

| Case | Kernel | Best fixed | Best ms | Picked (5 runs) | Selector ms | Selector / best | Overhead GPU / wall (ms) | Break-even, GPU (substeps) | Break-even, wall (substeps) |
|---|---|---|---:|---|---:|---:|---:|---:|---:|
| `block@32` | Q | S-atom | 0.0864 | S-atom x5 | 0.0866 | 1.002 | 36 / 54 | 8,340 | 12,433 |
| `block@32` | CK | S-atom | 0.0726 | **G-link x5** | 0.0823 | **1.133** | 29 / 47 | — | — |
| `uniform@32` | Q | S-atom | 0.1875 | S-atom x5 | 0.1880 | 1.002 | 64 / 86 | 6,856 | 9,118 |
| `uniform@32` | CK | S-atom | 0.1405 | S-atom x5 | 0.1457 | 1.037 | 54 / 75 | 7,705 | 10,709 |
| `clustered@32` | Q | G-coop 32 | 0.2324 | G-coop 32 x5 | 0.2287 | 0.984 | 124 / 147 | 10,655 | 12,613 |
| `clustered@32` | CK | S-atom | 0.2052 | S-atom x5 | 0.2013 | 0.981 | 88 / 110 | 8,576 | 10,728 |
| `jelly@32` | Q | S-atom | 0.0579 | S-atom x5 | 0.0605 | 1.045 | 31 / 48 | 10,770 | 16,520 |
| `jelly@32` | CK | S-atom | 0.0544 | S-atom x5 | 0.0532 | 0.977 | 25 / 41 | 9,093 | 15,179 |
| `uniform@64` | Q | G-link | 1.1828 | G-link x5 | 1.1846 | 1.002 | 216 / 256 | 3,660 | 4,333 |
| `uniform@64` | CK | G-link | 1.0032 | G-link x5 | 1.0042 | 1.001 | 225 / 269 | 4,484 | 5,366 |
| `clustered@64` | Q | S-atom | 0.7942 | S-atom x5 | 0.7960 | 1.002 | 162 / 201 | 4,084 | 5,051 |
| `clustered@64` | CK | S-atom | 0.6106 | S-atom x5 | 0.6098 | 0.999 | 168 / 211 | 5,519 | 6,909 |

1. **Right choice in 55 of 60 runs** (11 of 12 cases, all 5 runs each). Once
   chosen, those run at 0.977–1.045x the best fixed strategy.
2. **The miss, `block@32` CK, is systematic, not noise:** in all 5 runs the
   8-substep probes at the start timed G-link at 0.0764–0.0775 ms and S-atom
   at 0.0809–0.0813 ms, but over the whole run S-atom is faster (0.0726 vs
   0.0822 ms, fixed-strategy medians). The block falls from rest and hits the
   floor, so the first substeps do not represent the run. A selector that
   decides once at start-up cannot see this; re-probing later would. The
   cost of the miss is 13 % on a case that runs at 0.08 ms/substep.
3. **Stretch (within 5 % of best fixed, incl. overhead):** met for runs of at
   least 3,660–10,770 substeps counting GPU overhead (4,333–16,520 counting
   wall time), except `block@32` CK, which stays 13 % slower at any length.
   Same conclusion as on Iris Xe (2,021–6,452 / 2,544–8,177): only long runs
   amortize the selection.
4. CK vs Q with every kernel at its best strategy: CK 8.2–25.1 % faster in all
   6 cases ([`select/report.md`](select/report.md) §3). Pass timers are on in
   that report's §5 only.

## Viewer (release, 1080p fullscreen, FIFO, 144 Hz, 8 substeps/frame, 300 frames)

[`viewer.txt`](viewer.txt). "Sim GPU" is the mean GPU time of the simulation
passes per frame (8 substeps); the frame interval includes vsync waits, so
anything near 6.94 ms is capped by the 144 Hz display, not by the GPU.

| Case | Particles | Kernel | Strategy | Frame interval (ms) | fps | Sim GPU / frame (ms) |
|---|---:|---|---|---:|---:|---:|
| `uniform@64` | 65,536 | Q | S-atom | 8.514 | 117.5 | 8.384 |
| `uniform@64` | 65,536 | CK | S-atom | 8.073 | 123.9 | 7.143 |
| `clustered@64` | 65,536 | Q | S-atom | 7.219 | 138.5 | 6.797 |
| `clustered@64` | 65,536 | CK | S-atom | 6.973 | 143.4 | 5.098 |
| `jelly@64` | 32,768 | Q | S-atom | 6.960 | 143.7 | 3.784 |
| `jelly@64` | 32,768 | CK | S-atom | 6.969 | 143.5 | 3.185 |
| `uniform@128` | 262,144 | Q | G-link | 44.625 | 22.4 | 44.331 |
| `uniform@128` | 262,144 | Q | S-atom | 113.438 | 8.8 | 113.144 |
| `uniform@128` | 262,144 | CK | G-link | 55.948 | 17.9 | 55.819 |
| `uniform@128` | 262,144 | CK | S-atom | 91.552 | 10.9 | 91.147 |
| `clustered@128` | 262,144 | Q | G-link | 74.283 | 13.5 | 74.199 |
| `clustered@128` | 262,144 | Q | S-atom | 26.610 | 37.6 | 26.348 |
| `clustered@128` | 262,144 | CK | G-link | 58.486 | 17.1 | 58.330 |
| `clustered@128` | 262,144 | CK | S-atom | 23.180 | 43.1 | 22.904 |

1. **60 fps stretch on `clustered` Q: met with S-atom**, 138.5 fps (the
   2026-12-05 viewer run, G-link, had 53 fps). All six 64^3 runs are at
   117.5–143.7 fps; three of them are at the display's 144 Hz cap. With
   S-atom, `uniform@64` Q is slower than with G-link in that run (117.5 vs
   142.2 fps).
2. **262,144 particles (128^3):** above 30 fps only for `clustered` with
   S-atom (Q 37.6, CK 43.1 fps); `uniform@128` reaches at most 22.4 fps (Q
   G-link). Not real-time in general on this GPU.
3. At 128^3 the best strategy flips with the scene: G-link for `uniform`
   (S-atom 2.6x slower for Q), S-atom for `clustered` (2.8x faster than G-link
   for Q). CK is slower than Q in `uniform@128` with G-link (17.9 vs 22.4 fps),
   as in the [128^3 benchmark](../2026-12-06-rtx3050-laptop-windows-128/)
   (G-link Q/CK 0.973).
4. Frame rates come from the viewer's 300-frame mean, with pass timers on, in
   one run each: they are viewer measurements, not benchmarks under the paired
   protocol.

Local paths in the logs were replaced with repository-relative ones (or
`%USERPROFILE%`).
