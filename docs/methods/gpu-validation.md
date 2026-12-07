# GPU validation: what it catches and how to run it

Code: `src/gpu/context.cpp` (`GpuContext::create`, `debug_callback`),
`src/gpu/selftest.cpp`.

## How validation is enabled
- Debug builds (`debug` preset) enable `VK_LAYER_KHRONOS_validation` with
  synchronization validation (`VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT`)
  when the layer is installed. If it is missing, they warn and run without it.
- `--require-validation` turns validation on in any build (Release too) and
  makes a missing layer **or** a missing `VK_EXT_debug_utils` an error: the
  program prints the reason and exits with code 3. Without `VK_EXT_debug_utils`
  no messenger is installed, so no validation error could be counted and a
  "0 errors" result would mean nothing.
- Errors reported through the messenger are counted. `--selftest` fails
  (exit 1) if the count is not 0; the viewer shows the count in its panel.

Installing the layers: Linux `vulkan-validation-layers` (Arch) or
`vulkan-validationlayers` (Ubuntu/Debian); Windows: the LunarG Vulkan SDK.

## Running with validation
```sh
make selftest                                         # debug build: validation on if installed
build/debug/ckmpm --selftest --require-validation     # fail if validation cannot run
build/release/ckmpm --selftest --require-validation   # Release build, validation forced on
make run ARGS="--require-validation"                  # viewer with validation
```
Windows (VS 2022 Developer shell): `build\debug\ckmpm.exe --selftest --require-validation`.

## Headless check without a GPU: lavapipe
Mesa's lavapipe is a CPU Vulkan driver (Arch `vulkan-swrast`, Ubuntu
`mesa-vulkan-drivers`). Select it through the loader, as CI does:

```sh
# lvp_icd.json on Arch, lvp_icd.x86_64.json on Ubuntu
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.json \
  build/debug/ckmpm --selftest --require-validation
```
With the real GPU driver also installed, `--adapter llvmpipe` picks lavapipe
without the environment variable. Lavapipe checks API usage and correctness, not
performance; see [ci.md](ci.md).

## Synchronization validation is not enough on its own
Measured on Intel Iris Xe, Mesa 26.3.1, validation layer 1.4.363.1 (Arch),
2026-12-04, with temporary edits to `src/gpu/selftest.cpp` that were reverted:

| Case | Default settings | `syncval_shader_accesses_heuristic` on |
|---|---|---|
| Compute-write -> copy-read barrier removed | **not reported** (0 errors, PASS) | `READ_AFTER_WRITE hazard detected` (1 error, FAIL) |
| Copy recorded twice, no barrier between | `WRITE_AFTER_WRITE hazard detected` | (not re-run) |
| Unmodified selftest | 0 errors | 0 errors (no false positive) |

So with default settings, synchronization validation does not see memory
accesses made by shaders through descriptors; it only sees transfer, attachment
and similar accesses. The layer's `syncval_shader_accesses_heuristic` setting
(SPIR-V static analysis; off by default, the layer warns it can give false
positives and miss some accesses) catches the missing compute -> copy barrier.
Enable it with the environment variable

```sh
VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=1 build/debug/ckmpm --selftest --require-validation
```

(`$env:VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=1` in PowerShell),
or in vkconfig. Consequences for new compute passes (P2G, grid update, G2P, ...):

- Write the barrier for every dependent pass explicitly (synchronization2,
  exact stage and access masks) and review it; a clean default validation run
  does not prove it is there.
- Run new passes at least once with the heuristic on, and record here if it
  reports a false positive or misses a case.
- Check results against the CPU reference, not just "no validation errors".

## Debug labels and RenderDoc
Every `GpuTimer` scope (`src/gpu/timer.cpp`) also opens a `VK_EXT_debug_utils`
label region with the scope's name, so RenderDoc and validation messages show
`clear_grid`, `material`, `p2g`, `grid_update`, `g2p`, `points` and `imgui`
instead of anonymous dispatches. The context enables the extension whenever the
loader offers it (`GpuContext::debug_labels()`); with validation on,
vk-bootstrap enables it for the messenger already. Runs with
`--no-pass-timers` have no scopes and so no labels.

### Capturing with RenderDoc (any OS, no window needed)
`ckmpm --run --renderdoc-capture` captures one extra batch of 16 substeps
through RenderDoc's in-app API (`src/gpu/renderdoc.cpp`,
`third_party/renderdoc/renderdoc_app.h`): after warm-up it records the batch
with pass timers on (so every pass is labelled), wraps its submission in
`StartFrameCapture` / `EndFrameCapture`, then uploads the initial state again,
so the measured run, checks and outputs are unchanged. It only works when
RenderDoc is loaded into the process; otherwise it exits with code 2. Since a
headless `--run` has no window or swapchain, this needs no X11, Wayland or
desktop session.

```sh
# Linux (any session, even a text console)
renderdoccmd capture -w -c out/ckmpm build/release/ckmpm \
  --run --cells 64 --scene clustered --kernel ck --steps 256 --renderdoc-capture
RDC_FILE=out/ckmpm_capture.rdc RDC_OUT=out/actions.txt QT_QPA_PLATFORM=offscreen \
  qrenderdoc --python scripts/renderdoc/list_actions.py
```

```powershell
# Windows (renderdoccmd.exe and qrenderdoc.exe are in the RenderDoc folder)
renderdoccmd capture -w -c out\ckmpm build\release\ckmpm.exe `
  --run --cells 64 --scene clustered --kernel ck --steps 256 --renderdoc-capture
$env:RDC_FILE = "out\ckmpm_capture.rdc"; $env:RDC_OUT = "out\actions.txt"
$env:QT_QPA_PLATFORM = "offscreen"
qrenderdoc --python scripts\renderdoc\list_actions.py
```

`list_actions.py` writes the action tree (labels, dispatches with workgroup
counts, every pipeline barrier with its stage and access masks), a count of
each distinct barrier, and replayed GPU time per label. The replay runs each
command in isolation and the captured run itself is slowed by RenderDoc's
hooks, so use neither for performance; the timestamp queries are the
measurement. Open the `.rdc` in the RenderDoc GUI to browse resources and
take screenshots. The viewer can still be captured from the GUI (Launch
Application, then Capture Frame) where RenderDoc supports its window (Windows,
Linux X11 or XWayland). Tested with RenderDoc 1.46. Example:
[`docs/results/2026-12-07-renderdoc-iris-xe/`](../results/2026-12-07-renderdoc-iris-xe/).
