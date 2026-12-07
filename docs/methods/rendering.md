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
- **Domain-wall wireframe:** 12 edges (24 vertices, `VK_PRIMITIVE_TOPOLOGY_LINE_LIST`,
  `lineWidth = 1.0`, no vertex buffers) drawn by `shaders/box.vert` and
  `shaders/box.frag` across `[wall_lo, wall_hi]^3` so the slip-wall planes are
  visible. Drawn first inside the clearing render pass, with linear-to-sRGB
  encoding in `box.frag` (option 2 above: opaque, no blending).
- **Particles:** each particle is a flat-coloured square (3 pixels by
  default): 6 vertices per particle, position pulled from the simulator's position buffer in
  `shaders/points.vert` (no vertex buffers, no `largePoints` feature, no depth
  buffer).
- **Colour:** linear blue→orange ramp by height (`x.y`), encoded with
  `linear_to_srgb()` in `points.frag` (option 2 above: opaque, no blending).
  A colour-by-speed (`|v|`) toggle was skipped because `GpuSimulator` exposes
  `positions()` only and `src/sim/gpu_simulator.*` is owned by lane B; it can be
  added once a velocity-buffer accessor is exposed.
- **Orbit camera:** `OrbitCamera` in `src/viewer/camera.hpp` orbits around the
  domain centre `(0.5, 0.5, 0.5) * L` (left-drag to rotate, mouse wheel to zoom,
  "Reset camera" button or `C`; the mouse is ignored while ImGui captures it;
  arrow keys and auto-rotate: [viewer-ui.md](viewer-ui.md)).
- **Interactive controls:** the ImGui demo panel (scene, kernel, P2G strategy,
  cells, material, playback, per-pass timings, Q vs CK table, presentation
  mode) is described in [viewer-ui.md](viewer-ui.md). A rebuild builds the new
  `GpuSimulator` and `PointRenderer` first, then calls `vkDeviceWaitIdle` and
  destroys the old `PointRenderer` before the old `GpuSimulator`, without
  closing the window.
- **Point size:** `PointRenderer::record` takes the square size in pixels
  (default `kDefaultPointPixels` = 3, which `--record` keeps); the viewer
  passes the panel's point size times the window's pixel density.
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
