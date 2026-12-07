# RenderDoc capture of one viewer frame (Iris Xe), Q and CK

The course's midpoint deliverable asks for a RenderDoc capture next to the
per-pass timing table. This records one frame of the viewer for each kernel,
with every pass named by a debug label (added in the same change: each GPU
timer scope is also a `VK_EXT_debug_utils` label region).

- **Date (UTC):** 2026-12-07T05:30Z
- **Code:** `feat/debug-labels` at `4e10835` (= `dev` `b028fc8` + the debug
  labels and `scripts/renderdoc/`); release build
- **GPU / driver:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3
  (RenderDoc reports Vulkan 1.4.0, the version it exposes); Linux
  7.3.6-arch1-2, desktop session, XWayland (RenderDoc has no Wayland support)
- **Tool:** RenderDoc 1.46 (`renderdoccmd`, `qrenderdoc` Python API)
- **Scene:** `clustered`, 32^3 cells, 16,384 particles, G-link, 8 substeps per
  frame, window 1268x1520, FIFO
- **Data:** [`ck/`](ck/) and [`q/`](q/), each with `actions.txt` (the
  replayed action tree with labels, dispatch sizes and per-command GPU time,
  then per-label totals), `viewer.log` (the captured run's own timestamp
  averages over 900 frames) and `capture.log`
- **Capture files** (`ckmpm_frame431.rdc`, CK, 3.2 MB; `ckmpm_frame426.rdc`,
  Q, 3.1 MB) are not in the repository: they exceed the 1 MB file limit (2.2 MB
  even with `xz -9`). Regenerate them with the command below.

```sh
make release
scripts/renderdoc/capture.sh <out-dir> --cells 32 --scene clustered --kernel ck
scripts/renderdoc/capture.sh <out-dir> --cells 32 --scene clustered --kernel q
qrenderdoc <out-dir>/ckmpm_frame*.rdc    # to browse it
```

## What the frame contains

One command buffer per frame. For each of the 8 substeps, in order:

| Label | Dispatches per substep (Q / CK) | Workgroups | Work |
|---|---|---|---|
| `clear_grid` | 1 / 2 | 562 | zero the grid (CK: both staggered grids) |
| `material` | 1 / 1 | 256 | stress per particle, and G-link's linked-list insert (16,384 / 64) |
| `p2g` | 1 / 2 | 562 | G-link gather, one thread per grid node (33^3 / 64) |
| `grid_update` | 1 / 2 | 562 | momentum to velocity, gravity, walls |
| `g2p` | 1 / 1 | 256 | velocity, affine matrix and F back to particles |

Then `points` (2 draws in one dynamic-rendering pass: the domain box, and the
particles as 6-vertex quads) and `imgui` (2 indexed draws), then present. So a
frame is 40 dispatches for Q and 64 for CK, plus 4 draws.

## GPU time per label (one frame)

| Label | Q, capture (ms) | Q, live mean (ms) | CK, capture (ms) | CK, live mean (ms) |
|---|---:|---:|---:|---:|
| `clear_grid` | 0.047 | 0.050 | 0.115 | 0.145 |
| `material` | 0.344 | 0.348 | 0.564 | 0.724 |
| `p2g` | 8.337 (89.5 %) | 8.680 | 9.389 (87.8 %) | 6.508 |
| `grid_update` | 0.048 | 0.052 | 0.117 | 0.145 |
| `g2p` | 0.421 | 0.467 | 0.389 | 0.463 |
| `points` | 0.092 | 0.089 | 0.093 | 0.106 |
| `imgui` | 0.030 | 0.014 | 0.032 | 0.017 |
| **Frame** | 9.318 | 9.700 | 10.697 | 8.107 |

"Capture" is RenderDoc's `EventGPUDuration` for the one captured frame,
replayed command by command; "live mean" is the viewer's own timestamp queries
averaged over the 900 frames of the same run (`viewer.log`).

- **Both confirm that `p2g` dominates:** 88–90 % of the frame's GPU time in
  the capture, 80 % (CK) and 89 % (Q) in the live timers. This is the pass the P2G strategies
  ([`docs/methods/p2g-strategies.md`](../../methods/p2g-strategies.md)) work on.
- **The capture shows CK's structure:** two grids, so `clear_grid`, `p2g` and
  `grid_update` run twice per substep, each over a 33^3 node grid, while
  `material` and `g2p` run once over the particles.
- **Use the live timers, not the replay, for speed.** RenderDoc replays each
  command in isolation, so its times differ from the running program: CK's
  `p2g` is 9.39 ms replayed against 6.51 ms live (Q 8.34 vs 8.68 ms). The
  benchmark numbers in the other results come from the timestamp queries.
