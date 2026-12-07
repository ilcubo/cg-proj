# Rendering: swapchain format and colour encoding

Status as of the simulation base (clear + particle points + ImGui). Code:
`src/viewer/swapchain.cpp`, `src/viewer/viewer.cpp`, `src/viewer/imgui_layer.cpp`,
`src/viewer/point_renderer.cpp`, `shaders/points.vert`, `shaders/points.frag`.

## What the viewer does now
- The swapchain asks for `VK_FORMAT_B8G8R8A8_UNORM`, then
  `VK_FORMAT_R8G8B8A8_UNORM`, both with `VK_COLOR_SPACE_SRGB_NONLINEAR_KHR`
  (`Swapchain::build`). It is **UNORM, not SRGB**: the hardware does no
  linear-to-sRGB encoding on write. The display still interprets the bytes as
  sRGB-encoded.
- If the surface offers no UNORM format, vk-bootstrap falls back to whatever
  the surface has; an SRGB format is accepted with the warning
  `no UNORM swapchain format; using an SRGB format, so ImGui colours will look
  washed out`.
- The clear colour (`{0.08, 0.09, 0.11, 1}` in `begin_rendering`) is written
  as raw encoded values: 0.08 becomes byte 20, which the display shows as sRGB
  20, not as linear 0.08.
- Dear ImGui's style colours and its Vulkan backend assume a UNORM target:
  its colours are already sRGB-encoded values and its shader does no
  conversion. On an SRGB target they would be encoded twice (washed out).

## Rule for later passes (particles, shading)
Lighting and blending must happen in linear space, but the swapchain does not
encode. So a pass that computes linear colour must do one of:

1. **Preferred:** render into an offscreen linear target (for example
   `R16G16B16A16_SFLOAT`, or an `_SRGB` image so stores encode), then run a
   resolve/composite pass that writes sRGB-encoded values to the UNORM
   swapchain image, and only then draw ImGui on top (ImGui must stay last and
   write directly to the UNORM image).
2. Encode manually in the fragment shader before writing to the swapchain
   (`linear_to_srgb()` per channel). Acceptable for opaque output; wrong for
   blended output, because blending would then happen in encoded space.

Do not switch the swapchain to an SRGB format to "fix" particle colours: that
breaks ImGui (see above) and changes the clear colour.

## Particles and domain wireframe (lane D)
- **Domain-wall wireframe and floor grid:** `shaders/box.vert` and
  `shaders/box.frag` draw the 12 edges of `[wall_lo, wall_hi]^3`
  (`VK_PRIMITIVE_TOPOLOGY_LINE_LIST`, `lineWidth = 1.0`, no vertex buffers) with
  linear-to-sRGB encoding in `box.frag`. When `PointStyle::floor_grid` is enabled
  (used by the interactive viewer), `box.vert` draws 52 vertices: the 12 domain
  edges (floor edges emphasized) plus an 8×8 grid on `y = wall_lo`. Headless
  `--record` keeps the 24-vertex box unchanged.
- **Particles:** 6 vertices per particle (`shaders/points.vert`), position
  pulled from the simulator's position buffer (no vertex buffers, no depth
  buffer).
  - **Interactive viewer (`PointStyle::for_kernel`):** shaded sphere impostors
    using a cool blue ramp for Q (`Kernel::Quadratic`) and a warm orange/amber
    ramp for CK (`Kernel::Compact`), reinforcing the Q/CK colour convention.
    Outside the unit disc (`r^2 > 1`), `points.frag` outputs `alpha = 0.0` with
    binary pipeline blend (`SRC_ALPHA / ONE_MINUS_SRC_ALPHA` colour, `ZERO / ONE`
    alpha so destination alpha remains `1.0`), avoiding `discard` (which
    compiles to `OpDemoteToHelperInvocation` under Vulkan 1.3 and would require
    `shaderDemoteToHelperInvocation`) while keeping partial-alpha blending off on
    the UNORM target.
  - **Headless `--record` (`PointStyle{}` default):** keeps the classic
    blue-to-orange height ramp and flat opaque squares unchanged.
- **Orbit camera:** `OrbitCamera` in `src/viewer/camera.hpp` orbits around the
  domain centre `(0.5, 0.5, 0.5) * L` (left-drag to rotate, mouse wheel to zoom,
  "Reset camera" button or `C`; the mouse is ignored while ImGui captures it;
  arrow keys and auto-rotate: [viewer-ui.md](viewer-ui.md)). `view_proj` takes
  an optional `center_x_ndc` principal-point shift (`proj[2][0] -= center_x_ndc`)
  so the viewer centres the 3D scene in the free space right of the side panel
  (`0.0` in presentation mode and `--record`).
- **Interactive controls:** the ImGui demo panel (scene, kernel, P2G strategy,
  cells, material, playback, per-pass timings, Q vs CK bars, presentation
  mode) is described in [viewer-ui.md](viewer-ui.md). Valid setup edits render
  a 1-frame rebuild scrim first, then build the new `GpuSimulator` and
  `PointRenderer` before calling `vkDeviceWaitIdle` and destroying the old ones,
  without closing the window.
- **Point size:** `PointRenderer::record` takes the quad size in pixels
  (`kDefaultPointPixels = 3` for `--record`; `kViewerDefaultPointPixels = 4.5`
  in the viewer); the viewer multiplies by the window's pixel density.
- Drawn inside the clearing render pass, before ImGui. The frame records
  its simulation substeps (8 by default, 1–32 from the panel, none while
  paused) first, then a compute→vertex barrier; a
  vertex→compute execution barrier at the start of the frame protects the
  positions the previous frame in flight may still be drawing.

Any change to this (format, offscreen target, composite pass) is recorded here.

## Headless recording (`--run --record`)
`FrameRecorder` (`src/viewer/frame_recorder.*`) draws the same `PointRenderer`
passes as the viewer (wall box, then particles; `OrbitCamera` defaults from
`src/viewer/camera.hpp`; clear colour `kClearColor`) into an offscreen
`R8G8B8A8_UNORM` image. UNORM like the swapchain, because the shaders already
encode to sRGB, so the bytes match what the viewer shows. No ImGui. The image is
copied to a host-visible buffer and written as a binary PPM.

- **When:** frame 0 before the first step, then every round(1 / (fps dt))
  steps. `run_sim` stops its batch loop at those steps (as for `--check-every`
  and `--trace`). Each capture is its own submission, waited on a fence, so it
  never sits inside a timed batch.
- **Sync:** compute -> vertex barrier at the start (the positions come from
  the last batch's g2p), image layout transitions around the pass and the
  copy, copy -> host barrier before reading, and a vertex -> compute execution
  barrier at the end (the next batch overwrites the positions).
- **Cost (Iris Xe, `jelly`, 5000 steps, 122 frames at 1280x720):**
  `ms/substep` 0.228 plain vs 0.243–0.252 with recording (3 runs each); split
  at the same steps without rendering (`--trace-every 41`): 0.225–0.230. So
  the slowdown comes from rendering between batches, not from the split.
  Benchmarks run without `--record`.
- **Physics unchanged:** a 1000-step `block` run with and without recording
  differs by `pos_rmse_norm` 6.1e-7, the same order as two plain runs
  (5.1e-7; G-link sums are not bit-reproducible).
- **Selftest:** `record` renders a 160x90 frame of `block` and checks the
  corner pixel is the clear colour and some pixels are drawn (lavapipe in CI,
  with validation).
