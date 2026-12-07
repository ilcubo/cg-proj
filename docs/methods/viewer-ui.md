# Viewer UI: the demo panel

How the interactive viewer (`ckmpm` without `--run` / `--selftest`) is driven
from the GUI, for live demos and the presentation. Rendering details (swapchain,
colour encoding, sphere impostors, floor grid) are in [rendering.md](rendering.md).

Code: `src/viewer/ui.{hpp,cpp}` (ImGui windows, overlays, keys),
`src/viewer/demo_state.{hpp,cpp}` (settings, scene minimums, formatting, verdict,
session log; no ImGui, unit-tested in `tests/test_demo_state.cpp`),
`src/viewer/frame_stats.{hpp,cpp}` (EMA timer statistics + 0.5 s display
snapshot throttling, also tested there), `src/viewer/imgui_layer.{hpp,cpp}`
(theme, HiDPI scale, embedded Roboto Medium font), `src/viewer/viewer.cpp`
(frame loop and 1-frame deferred rebuild scrim), `GpuSimulator::set_live_params`
(`src/sim/gpu_simulator.cpp`).

| Panel | Presentation mode | Help (F1) |
|---|---|---|
| ![panel](img/viewer-demo-panel.png) | ![presentation](img/viewer-presentation.png) | ![help](img/viewer-help.png) |

The `--exercise-ui` run, start to end (480 px, 8 fps):
![tour](img/viewer-tour.gif)

The numbers in these images come from a debug build on Iris Xe in
power-saving mode with validation on; they illustrate the UI and are not
results.

## Layout and controls

The panel is docked on the left, full height, 23 font heights wide, with the
3D view centred on the remaining free area (`OrbitCamera::view_proj`
principal-point offset `panel_right_frac`). Everything visible at startup fits
within `1280×800` logical without scrolling:

| Region | Contents | Applies |
|---|---|---|
| **Pinned top** | active method title + subtitle (`CK-MPM` orange / `Quadratic MLS-MPM` blue), two-segment `Q quadratic` / `CK compact` toggle, 2-column left-labelled setup (`Scene`, `Grid` chips `16–128` + `…` custom popup `8–256`, `P2G transfer` with inline meanings, `Group width` for G-coop), compact `Simulation` & `Progress` summary (`× real time`), Play/Pause, Step, Restart, and `Substeps` slider (1–32, default 8) | playback: immediately; setup: **rebuild** |
| **Scrollable middle** (collapsed by default) | `Material & Δt · live` (E, ν, ρ, gravity vector + Earth/Zero-g, CFL or fixed Δt, derived Δt and wave speed, Reset); `Performance` (0.5 s throttled GPU ms/substep & pass bars in µs/ms + live frame plot); `Session log (N)` (5-row scrollable history + Clear); `View` (point size, auto-rotate, UI scale, camera, fullscreen); `Device` (GPU, driver, validation errors, float atomics, memory, swapchain, present mode) | live material: **no restart**; view: immediately |
| **Pinned bottom** | `Q vs CK` comparison card (Q blue and CK orange bars on a shared scale, plain verdict sentence `"CK is X% faster than Q"` / `"slower"` after 60 frames each, one-line `"Live, timers on · bench & accuracy: docs/results/"` caveat) and `F1 Help` / `Tab Present` buttons | — |

### Rebuild vs live, scrim, and error handling
- **Scene minimum grid sizes:** `check_setup` knows each scene's minimum cell
  count (`block` 15, `jelly`/`jelly-wall`/`clustered` 8,
  `cantilever`/`cantilever-small`/`jelly-collide` 24, `uniform` 31). Grid
  presets below the active scene's minimum are greyed out with a tooltip;
  switching to a scene with a larger minimum automatically raises the grid to
  the smallest valid preset.
- **1-frame rebuild scrim:** valid setup changes queue `PendingRebuild` so
  the viewer renders one frame with a dimmed viewport scrim
  (`"Rebuilding CK · G-link · 128³…"`) before blocking on `build_sim`.
- **Safe failure:** the new `GpuSimulator` and `PointRenderer` are built before
  the old ones are destroyed. Failures (for example missing float atomics for
  S-atom, or out of memory) keep the old simulation running, restore the
  widgets, and show a plain-English message (`human_rebuild_error`; raw text
  stays in the tooltip and verbose log).
- **Scene change resets material** to `scene_default_live`; changing only
  kernel, strategy, or grid keeps the user's live parameters.
- **Kernel switch with G-coop:** a width at the old kernel's default moves to
  the new kernel's default (`32` for Q, `16` for CK, `with_kernel`); custom
  widths stay.
- **Live** (E, ν, ρ, gravity, CFL / fixed Δt): waits for GPU idle, calls
  `GpuSimulator::set_live_params`, and continues without resetting particles or
  step counts (`time = time_base + (step - step_base) * dt`).

### What the timings are
All numbers come from the existing `GpuTimer` scopes (one per pass per
substep, plus `points` and `imgui`), resolved after each frame's fence:

- **Display smoothing:** `FrameStats::update_display` latches numbers every
  `0.5 s` (and immediately on the first simulation frame after a rebuild) so
  text labels and pass bars do not jitter frame-to-frame, while the history plot
  tracks every frame's EMA sample (weight `0.05`).
- **Session log ("Q vs CK"):** every frame running substeps adds its ms per
  substep after 10 warm-up frames. Q and CK pair on matching scene, cells, and
  strategy (for G-coop: equal widths, or each kernel at its default). The
  verdict appears once both have at least `60` logged frames. Everything resets
  when the viewer closes.

## Presentation mode
`Tab` or `P` (or `--presentation`) hides the panel, sets the UI scale to
`1.5×`, and centres the 3D view on the full window. A top-left badge shows the
method in its colour, scene, grid, particles, strategy, GPU ms/substep,
real-time multiplier, and simulated time (no vsync-capped fps). The bottom-left
card renders the exact same `Q vs CK` bar widget and colour rule as the panel.
`F1` opens the shortcut reference anchored to the right side so it does not
overlap the badges.

## Keys and mouse
Shown in the help window (`F1` or `H`). Ignored while editing a text field.

| Input | Action |
|---|---|
| Left-drag / arrow keys | orbit |
| Wheel, `+` / `-` | zoom |
| `C` / `A` | reset camera / auto-rotate |
| `Space` | play / pause |
| `.` or `N` | step one frame of substeps (pauses) |
| `R` | restart the scene |
| `[` / `]` | fewer / more substeps per frame |
| `K` | switch kernel Q / CK (restarts) |
| `1`–`8` | pick a scene in `scene_names()` order (2-tap confirm if live material was customized) |
| `Tab` or `P` | presentation mode |
| `F11` or `F` | fullscreen |
| `Esc` | close help, then leave presentation mode |

## Font and HiDPI scaling
- **Typography:** `cmake/Fonts.cmake` embeds Dear ImGui's bundled
  `Roboto-Medium.ttf` (Apache-2.0, 159 KiB, uniform tabular digit widths and
  Greek/superscript coverage: `ν`, `ρ`, `Δt`, `µs`, `³`, `×`, `·`). Loaded
  via `AddFontFromMemoryTTF` into Dear ImGui's dynamic font atlas at 16 pt
  base size; `ImGuiLayer::set_scale` applies `content_scale * ui_scale * 1.5`
  (in presentation mode).
- **Window:** created with `SDL_WINDOW_HIGH_PIXEL_DENSITY`; particle diameter
  scales by pixel density so points look consistent across 1× and 2× displays.
- No `imgui.ini` is written: every start has the same clean layout.

## Command line and verification
All CLI options still set the initial scene, kernel, strategy, G-coop width,
and cells; `--presentation` and `--exercise-ui` remain viewer-only options.

Checked on Iris Xe (Mesa 26.3.1, debug build, `--require-validation`):
`make test`, `make selftest` (with `VK_KHRONOS_VALIDATION_SYNCVAL_SHADER_ACCESSES_HEURISTIC=1`),
`--frames 1300 --exercise-ui`, and `--frames 400 --exercise-window`: all `0`
validation errors.

## Not done
- Colour by speed: the point shader reads positions only (see
  [rendering.md](rendering.md)).
- Time scrubbing / rewinding, icon glyphs, and a 1-click auto-compare macro:
  not included.
- The panel layout is not saved between runs (deliberate).
