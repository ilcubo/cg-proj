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

`scripts/renderdoc/capture.sh OUT_DIR [viewer args]` captures one viewer frame
on Linux: it starts the release viewer under `renderdoccmd` (through XWayland,
since RenderDoc has no Wayland support), triggers the capture from
`qrenderdoc --python scripts/renderdoc/trigger_capture.py`, and writes the
labelled action tree with per-label GPU time (`list_actions.py`). Replay times
are per command in isolation and differ from live timing; use the timestamp
queries for performance numbers. Example:
[`docs/results/2026-12-07-renderdoc-iris-xe/`](../results/2026-12-07-renderdoc-iris-xe/).
