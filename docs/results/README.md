# docs/results — what we measured

One directory per experiment. Each records the date, commit, GPU / OS /
driver, the exact command, the raw data, and the result table. Claims in the
report must trace back to a file here. Directories are dated records: a later
run supersedes an earlier one by saying so in its own README, and the older
one stays.

GPUs: Intel Iris Xe (TGL GT2, Mesa ANV, Linux) and NVIDIA RTX 3050 Laptop
(NVIDIA 610.91, Windows 11). Benchmark protocol (all speed runs): 5
randomized paired blocks, 32 warm-up substeps, >= 500 ms GPU time per run,
median ms/substep (`scripts/bench/run_bench.py`, tables by
`scripts/bench/report.py`).

## Speed: CK vs Q and P2G strategies

| Directory | GPU | What |
|---|---|---|
| [2026-12-08-rtx3050-laptop-windows-final](2026-12-08-rtx3050-laptop-windows-final/) | RTX 3050 | **Final** full campaign (8 cases × Q/CK, all strategies incl. S-atom, S-atom-fx, `+fused`, and updated 6-candidate selector) with dedicated grid memory (`grid memory: dedicated`); supersedes all earlier RTX timing runs |
| [2026-12-08-intel-iris-xe-linux-campaign](2026-12-08-intel-iris-xe-linux-campaign/) | Iris Xe | **Final** full campaign (8 cases × Q/CK, incl. S-atom-fx and `+fused`, bitwise and overflow checks); supersedes earlier Iris runs for strategy comparisons (do not quote its old-candidate `select` rows) |
| [2026-12-08-strategy-select-iris-xe](2026-12-08-strategy-select-iris-xe/) | Iris Xe | **Final** Iris Xe selector evaluation with S-atom-fx candidates (6 cases × Q/CK, 10/12 within 5%) |
| [2026-12-08-rtx3050-grid-placement](2026-12-08-rtx3050-grid-placement/) | RTX 3050 | Root-cause diagnosis of VMA 32 MiB grid-placement slowdown (block-size sweep, per-buffer isolation, before/after A/B for PR #51) |
| [2026-12-06-rtx3050-laptop-windows](2026-12-06-rtx3050-laptop-windows/) | RTX 3050 | Main benchmark (6 cases, G-link/G-coop/S-atom), machine info, selftest and GPU-vs-CPU checks (**timings superseded** by 2026-12-08 final run due to grid-placement bias; correctness checks valid) |
| [2026-12-06-rtx3050-laptop-windows-128](2026-12-06-rtx3050-laptop-windows-128/) | RTX 3050 | 128^3 (262,144 particles) (**timings superseded** by 2026-12-08 final run due to grid-placement bias) |
| [2026-12-06-rtx3050-laptop-windows-ablations](2026-12-06-rtx3050-laptop-windows-ablations/) | RTX 3050 | G-cser and G-coop widths 8–128, S-atom (**timings superseded** due to grid-placement bias) |
| [2026-12-07-rtx3050-laptop-windows-gaps](2026-12-07-rtx3050-laptop-windows-gaps/) | RTX 3050 | Debug runs with validation (0 errors), every-step beam check, selector, viewer with S-atom and 262,144 particles (**selector/timings superseded** by 2026-12-08 final run; correctness valid; viewer fps are pre-fix lower bounds) |
| [2026-12-06-intel-iris-xe-linux-rerun](2026-12-06-intel-iris-xe-linux-rerun/) | Iris Xe | Full rerun on the same simulation code as the RTX 3050 run: tests, checks, benchmark, 128^3, ablation, viewer |
| [2026-12-07-intel-iris-xe-linux-tty](2026-12-07-intel-iris-xe-linux-tty/) | Iris Xe | Controlled rerun from a text console (no desktop), incl. selector; matches the 2026-12-06 rerun within 0.3–0.7 % median |
| [2026-12-05-intel-iris-xe-linux-validated](2026-12-05-intel-iris-xe-linux-validated/) | Iris Xe | Main benchmark after the physics was validated; same-strategy addendum |
| [2026-12-05-intel-iris-xe-linux-128](2026-12-05-intel-iris-xe-linux-128/) | Iris Xe | 128^3 |
| [2026-12-05-p2g-ablations-iris-xe](2026-12-05-p2g-ablations-iris-xe/) | Iris Xe | G-cser and G-coop widths; recheck after the width became compile-time |
| [2026-12-06-strategy-select-iris-xe](2026-12-06-strategy-select-iris-xe/) | Iris Xe | Init-time selector vs fixed strategies, overhead and break-even |
| [2026-12-08-fused-grids-iris-xe](2026-12-08-fused-grids-iris-xe/) | Iris Xe | `--fuse-grids` before/after: CK G-link 27.7 % faster on `clustered` 32^3, no change at 128^3 or with G-coop; Q control; RenderDoc capture (80 dispatches) |
| [2026-12-05-intel-iris-xe-linux](2026-12-05-intel-iris-xe-linux/) | Iris Xe | Preliminary run before the physics fixes; superseded, do not quote |

## Correctness and accuracy

| Directory | What |
|---|---|
| [2026-12-05-gpu-vs-cpu](2026-12-05-gpu-vs-cpu/) | GPU vs CPU reference on `block`, 2000 steps, both kernels; slip-wall fix |
| [2026-12-05-jelly-gpu-vs-cpu](2026-12-05-jelly-gpu-vs-cpu/) | Same check on `jelly` |
| [2026-12-06-beam-every-step](2026-12-06-beam-every-step/) | GPU vs CPU at every one of 500 steps, both beams, 32^3 and 64^3 |
| [2026-12-07-renderdoc-iris-xe](2026-12-07-renderdoc-iris-xe/) | Headless RenderDoc capture of 16 substeps, Q and CK at 64^3: labelled passes, dispatch sizes, one global compute barrier per dispatch (captures included) |
| [2026-12-05-authors-crosscheck](2026-12-05-authors-crosscheck/) | One step against the CK-MPM authors' Python demo |
| [2026-12-05-mass-error](2026-12-05-mass-error/) | Grid mass error, det F, finiteness over 96 runs |
| [2026-12-05-cantilever](2026-12-05-cantilever/) | Q vs CK against beam theory at 32^3, 64^3, 128^3 |
| [2026-12-05-energy-split](2026-12-05-energy-split/) | Where CK's extra energy loss goes (contact vs flight) |
| [2026-12-05-impact-wall-vs-mirror](2026-12-05-impact-wall-vs-mirror/) | Impact at a wall vs a mirror image: is the wall rule the cause? |

## Viewer

| Directory | What |
|---|---|
| [2026-12-05-viewer-1080p](2026-12-05-viewer-1080p/) | 1080p frame rate, render vs simulation cost; Iris Xe and RTX 3050 |
