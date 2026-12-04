# Rendering: swapchain format and colour encoding

Status as of the project skeleton (viewer shell: clear pass + ImGui). Code:
`src/viewer/swapchain.cpp`, `src/viewer/viewer.cpp`, `src/viewer/imgui_layer.cpp`.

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

Any change to this (format, offscreen target, composite pass) is recorded here.
