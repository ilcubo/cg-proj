# RenderDoc capture of 16 simulation substeps (Iris Xe), Q and CK

The course's midpoint deliverable asks for a RenderDoc capture next to the
per-pass timing table. This records one batch of 16 substeps of the headless
simulation for each kernel, with every pass named by a debug label, and lists
the dispatches and the pipeline barriers between them.

- **Date (UTC):** 2026-12-07T06:33Z
- **Code:** `feat/debug-labels` at `e2fb4f6` (= `dev` `b028fc8` + debug
  labels and `--renderdoc-capture`); release build
- **GPU / driver:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3
  (RenderDoc reports Vulkan 1.4.0, the version it exposes); Linux
  7.3.6-arch1-2
- **Tool:** RenderDoc 1.46 (`renderdoccmd`; `qrenderdoc --python` with
  `QT_QPA_PLATFORM=offscreen`). Captured and analysed with `DISPLAY` and
  `WAYLAND_DISPLAY` unset: no window and no display server involved.
- **Case:** `clustered`, 64^3 cells (65^3 grid nodes), 65,536 particles, G-link
  (the fastest strategy for both kernels at 64^3 on this GPU)
- **Data:** [`q/`](q/) and [`ck/`](ck/), each with
  - `ckmpm_capture.rdc.xz`: the capture (`xz -d` it, then open it in the
    RenderDoc GUI; 34–38 KB compressed, 1.1 MB raw);
  - `actions.txt`: the action tree from
    [`scripts/renderdoc/list_actions.py`](../../../scripts/renderdoc/list_actions.py):
    labels, dispatches with workgroup counts, every barrier in place, then
    barrier counts and replayed time per label;
  - `run.log`: the `ckmpm` run that took it.

```sh
for k in q ck; do
  renderdoccmd capture -w -c $k/ckmpm build/release/ckmpm \
    --run --cells 64 --scene clustered --kernel $k --steps 256 --renderdoc-capture
  RDC_FILE=$k/ckmpm_capture.rdc RDC_OUT=$k/actions.txt QT_QPA_PLATFORM=offscreen \
    qrenderdoc --python scripts/renderdoc/list_actions.py
done
```

(Windows: the same two commands with `renderdoccmd.exe`, `qrenderdoc.exe` and
`build\release\ckmpm.exe`; see
[`docs/methods/gpu-validation.md`](../../methods/gpu-validation.md).)

## What a substep contains

One command buffer per batch, one `batch` label around it, then per substep:

| Label | Dispatches (Q / CK) | Workgroups | Work |
|---|---|---:|---|
| `clear_grid` | 1 / 2 | 4,292 | zero the grid nodes (65^3 / 64); CK: both staggered grids |
| `material` | 1 / 1 | 1,024 | stress per particle (65,536 / 64), and G-link's linked-list insert |
| `p2g` | 1 / 2 | 4,292 | G-link gather, one thread per grid node |
| `grid_update` | 1 / 2 | 4,292 | momentum to velocity, gravity, walls |
| `g2p` | 1 / 1 | 1,024 | velocity, affine matrix and F back to the particles |

So 16 substeps are 80 dispatches for Q and 128 for CK; CK runs the three grid
passes once per grid.

## Synchronization

Every dispatch is preceded by one global memory barrier, the same in all 208:

```
COMPUTE_SHADER / SHADER_STORAGE_WRITE  ->  COMPUTE_SHADER / SHADER_STORAGE_READ | SHADER_STORAGE_WRITE
```

(80 in Q, 128 in CK; no buffer or image barriers.) Each pass therefore sees
every storage write of the one before it, which covers this pass chain
(`material` writes the stress and links that `p2g` reads, `p2g` writes the
grid that `grid_update` reads, and so on); the debug runs with validation
report 0 errors.

The capture also shows the synchronization is conservative: in CK the two
dispatches of `clear_grid`, of `p2g` and of `grid_update` each work on a
different grid, yet a full barrier separates them, so 3 of CK's 8 barriers per
substep may order work that does not need ordering. Whether dropping them
saves measurable time is not tested here.

## Timing (not a measurement)

`actions.txt` ends with RenderDoc's replayed GPU time per label. It is not used
for any result: the replay times each command in isolation, and two captures
of the same case differed by up to 2x (Q `p2g` 62 ms in a first capture,
32 ms in this one, for the same 16 substeps). The captured run is also slowed
by RenderDoc's hooks: `run.log` shows 3.21 ms/substep (Q) and 2.48 ms (CK),
against 2.81 and 2.23 ms in the controlled benchmark
([`../2026-12-07-intel-iris-xe-linux-tty/`](../2026-12-07-intel-iris-xe-linux-tty/)).
Per-pass times come from the timestamp queries; there, `p2g` is 80 % (Q) and
64 % (CK) of a G-link substep at `clustered@64`.
