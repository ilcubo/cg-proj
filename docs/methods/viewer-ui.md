# Viewer UI: the demo panel

How the interactive viewer (`ckmpm` without `--run` / `--selftest`) is driven
from the GUI, for live demos and the presentation. Rendering details (swapchain,
colour encoding, point pass) are in [rendering.md](rendering.md).

Code: `src/viewer/ui.{hpp,cpp}` (ImGui windows and keys),
`src/viewer/demo_state.{hpp,cpp}` (settings, validation, session log; no ImGui,
unit-tested in `tests/test_demo_state.cpp`), `src/viewer/frame_stats.{hpp,cpp}`
(timer statistics, also tested there), `src/viewer/viewer.cpp` (frame loop that
applies the requests), `GpuSimulator::set_live_params`
(`src/sim/gpu_simulator.cpp`).

| Panel | Presentation mode | Help (F1) |
|---|---|---|
| ![panel](img/viewer-demo-panel.png) | ![presentation](img/viewer-presentation.png) | ![help](img/viewer-help.png) |

The `--exercise-ui` run, start to end (480 px, 8 fps):
![tour](img/viewer-tour.gif)

The numbers in these images come from a debug build on Iris Xe in
power-saving mode with validation on; they illustrate the UI and are not
results.

## What the panel does

The panel is docked on the left, full height, 22 font heights wide, slightly
translucent. Every control has a one-line tooltip. Sections:

| Section | Contents | Applies |
|---|---|---|
| (top, always shown) | method name in its colour (Q blue, CK orange), scene, grid, particle count, simulated time, step, dt; Play/Pause, Step, Restart; substeps per frame (1–32, default 8 as in spec §9) with the simulated time per frame and the simulated / real time ratio; a red line if the validation layers reported errors | playback: immediately |
| Scene and method | scene (with a description), kernel Q / CK, P2G strategy (S-atom greyed out without float atomics), G-coop width (only for G-coop; the kernel's default is marked), grid cells (presets 16–128 or any value 8–256, applied on Enter) | **rebuild and restart** |
| Material and time step (collapsed) | E (Pa), nu, rho (kg/m^3), gravity vector (m/s^2) with Earth / zero-g buttons, CFL number or a fixed dt (s); derived dt and wave speed; "Reset to scene defaults" | **live**, no restart |
| Q vs CK, this session | CK / Q ratio of the mean GPU time per substep for the current scene, grid and strategy once both kernels have at least 60 logged frames; table of every setup measured in this session | — |
| Performance | frame interval and fps; simulation GPU ms per substep and per frame; plot of the last 240 frames; one bar per simulation pass (ms per substep); point and ImGui pass times | — |
| View (collapsed) | point size, auto-rotate and its speed, UI scale, reset camera, presentation mode, fullscreen | immediately |
| Device (collapsed) | GPU, driver, validation state and error count, float-atomic support, simulation buffer memory, swapchain size, present mode | present mode: next frame |

### Rebuild vs live
- **Rebuild** (scene, kernel, strategy, G-coop width, cells): these change
  buffer sizes, pipelines or the particle set. The loop checks the setup
  (`check_setup`: cells in [8, 256], known scene, valid width, float atomics
  for S-atom), builds the new `GpuSimulator` and `PointRenderer` while the old
  ones still exist, then waits for the GPU (`vkDeviceWaitIdle`), drops the
  timer results still in flight and replaces them. If anything throws (for
  example `cantilever` needs at least 24 cells; out of memory), the old
  simulation keeps running, the widgets go back to its setup and the error is
  shown in the panel and as a red notification. Building first briefly holds
  both simulations in GPU memory; that is the price of never ending up with no
  simulation.
- **Scene change resets the material** to that scene's defaults
  (`scene_default_live`: `SimParams` defaults plus `apply_scene_params`, e.g.
  E = 5 MPa for `cantilever-small`, g = 0 for the impact scenes). Changing only
  kernel, strategy or cells keeps the material the user set.
- **Kernel switch with G-coop:** a width at the old kernel's default moves to
  the new kernel's default (32 for Q, 16 for CK, `with_kernel`); a width the
  user picked stays.
- **Live** (E, nu, rho, gravity, CFL / fixed dt): only the uniform buffer
  changes. The loop waits for the GPU, then `GpuSimulator::set_live_params`
  recomputes `Derived` and re-uploads the uniforms; the particles and the step
  counter are kept. Simulated time continues at the new dt
  (`time = time_base + (step - step_base) * dt`, both bases reset to 0 by
  `upload()`, so `--run` keeps computing `step * dt` exactly as before).
  `set_live_params` throws if anything that needs a rebuild differs. While a
  slider is dragged this waits for the GPU once per frame; acceptable for a
  demo, and nothing is timed for results here.
- **Restart** re-uploads the scene's initial particles and keeps every
  setting, including the live material.

### What the timings are
All numbers come from the existing `GpuTimer` scopes (one per pass per
substep, plus `points` and `imgui`), resolved after each frame's fence:

- Per pass: the scopes with the same name in a frame are summed (CK's two
  grids, every substep), divided by the frame's substeps, and averaged with an
  exponential moving average (weight 0.05).
- Simulation GPU ms per substep: the sum of all simulation scopes in a frame
  divided by its substeps. Timestamps between passes add a small overhead, so
  this is higher than `--run --no-pass-timers`; the panel says so and points
  to `docs/results/`.
- Session log ("Q vs CK"): every frame that ran substeps adds its ms per
  substep to the entry of the current setup, except the first 10 frames after a
  rebuild (warm-up). Q and CK entries pair up when scene, cells and strategy
  match (for G-coop: equal widths, or each kernel at its default). The ratio
  is shown only when both have at least 60 frames. Everything resets when the
  viewer closes; nothing is written to disk.
- A rebuild clears the statistics, so the `--frames` summary printed at exit
  covers the last setup only (unchanged when the panel is not touched).

## Presentation mode
`Tab` or `P` (or `--presentation` at start) hides the panel and enlarges the
whole UI by 1.5x. A translucent overlay at the top left shows the method in its
colour, scene, grid, particles, P2G strategy, GPU ms per substep, fps and
simulated time, plus the CK / Q ratio once measured. A faint hint at the bottom
right names the keys for the panel and help. A "PAUSED" badge and short
notifications (rebuilds, errors) appear at the top centre in both modes.

## Keys and mouse
Shown in the help window (`F1` or `H`). Keys are ignored only while a text
field is being edited.

| Input | Action |
|---|---|
| Left-drag / arrow keys | orbit |
| Wheel, `+` / `-` | zoom |
| `C` / `A` | reset camera / auto-rotate |
| `Space` | play / pause |
| `.` or `N` | step one frame of substeps (pauses) |
| `R` | restart the scene |
| `[` / `]` | fewer / more substeps per frame |
| `K` | switch kernel (rebuild) |
| `1`–`8` | pick a scene in `scene_names()` order (rebuild) |
| `Tab` or `P` | presentation mode |
| `F11` or `F` | fullscreen |
| `Esc` | close help, then leave presentation mode |

## Scaling (HiDPI, projector)
- The window is created with `SDL_WINDOW_HIGH_PIXEL_DENSITY`, so on scaled
  Wayland/macOS displays the swapchain has the full pixel size. The particle
  square size is multiplied by the pixel density so it looks the same.
- ImGui uses its embedded vector font (sharp at any size) at 16 pt. The UI
  scale is the window's content scale (`SDL_GetWindowDisplayScale /
  SDL_GetWindowPixelDensity`, so 1.5 for a 150 % Windows desktop) times the
  user's "UI scale" (0.75–2.5) times 1.5 in presentation mode. Spacing is
  rescaled from a copy of the unscaled theme (`ImGuiLayer::set_scale`) when
  any factor changes. The panel is laid out again whenever the window size or
  the scale changes.
- No `imgui.ini` is written: every start has the same clean layout.

## Command line (unchanged behaviour)
The CLI still sets the starting scene, kernel, strategy, G-coop width and
cells; every existing option works as before. Two viewer-only options were
added:
- `--presentation`: start in presentation mode.
- `--exercise-ui`: a verification aid like `--exercise-window`. It drives 23
  panel actions through the same `UiState` / `UiRequests` path as the mouse,
  every 45 loop iterations: kernel CK, G-coop, width 8, G-cser, S-atom (fails
  cleanly without float atomics), G-link at 48 cells, scene `jelly`, live
  material and fixed dt, 1 and 32 substeps, pause / step / play, restart,
  scene defaults, presentation and help on / off, UI scale 1.5 with 5 px points
  and auto-rotate, an invalid setup (`cantilever` at 8 cells, must fail and keep
  running), back to the start setup, and the start setup on the other kernel.
  With `--frames` the run lasts until both the frame count and the script are
  done, and validation errors fail it as before.

Checked on Iris Xe (Mesa 26.3.1, debug build, `--require-validation`):
`--frames 1500 --exercise-ui` and `--frames 400 --exercise-window`, both 0
validation errors.

## Not done
- Colour by speed: the point shader reads positions only (see
  [rendering.md](rendering.md)).
- Time scrubbing / rewinding: not needed for the talk.
- The panel layout is not saved between runs (deliberate).
