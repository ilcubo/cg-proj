# Viewer at 1080p: render vs simulation cost (Iris Xe)

Spec section 8 wants rendering timed separately from simulation, and section 9
a real-time viewer (>= 30 fps at 1080p, 65,536 particles, 8 substeps/frame; the
target is stated for the RTX 3050).

- **Date:** 2026-12-05
- **Code:** `2aec645` (`feat/impact-scenes`; runs used the same code before clang-format) (adds viewer
  `--cells`, `--fullscreen` and the swapchain-size line)
- **GPU:** Intel(R) Iris(R) Xe Graphics (TGL GT2), Mesa 26.3.1-arch1.3 (ANV,
  Vulkan 1.4.363), Linux 7.3.6-arch1-2 (niri, Wayland); release build (no
  validation layers), G-link
- **Display:** external 1920x1080 monitor at **50 Hz**, FIFO (vsync), so
  frames are capped at 50 fps; swapchain 1920x1080 in every run (logged)
- **Raw data:** [`viewer.log`](viewer.log); screenshot:
  [`../../methods/img/viewer-1080p-uniform-64-ck.png`](../../methods/img/viewer-1080p-uniform-64-ck.png)

```sh
for s in uniform clustered jelly; do for k in q ck; do
  ./build/release/ckmpm --fullscreen --frames 300 --cells 64 --scene $s --kernel $k
done; done
```

Per-frame GPU times are means over the 300 frames of the viewer's own
timestamp scopes (8 substeps of simulation, then `points` and `imgui`).
The scenes evolve while the viewer runs (they fall and settle), so the
simulation numbers differ from the fixed-state benchmark and are not a
substitute for it.

## Results (64^3)

| Scene (particles) | Kernel | Simulation / frame (ms) | Points render (ms) | ImGui (ms) | Frame interval (ms) | fps |
|---|---|---:|---:|---:|---:|---:|
| uniform (65,536) | Q | 20.55 | 0.37 | 0.016 | 21.08 | 47.4 |
| uniform (65,536) | CK | 15.77 | 0.34 | 0.015 | 19.99 | 50.0 (vsync) |
| clustered (65,536) | Q | 23.97 | 1.10 | 0.017 | 25.24 | 39.6 |
| clustered (65,536) | CK | 18.71 | 1.17 | 0.018 | 20.16 | 49.6 |
| jelly (32,768) | Q | 9.93 | 0.16 | 0.014 | 19.96 | 50.1 (vsync) |
| jelly (32,768) | CK | 9.16 | 0.16 | 0.014 | 19.95 | 50.1 (vsync) |

## Findings

1. **Rendering is cheap:** drawing 65,536 particles at 1080p takes 0.34–1.17
   ms (more for `clustered`, whose dense clumps overdraw), under 6 % of a
   frame; the frame rate is set by the simulation.
2. **The real-time target is met on Iris Xe** for both kernels (39.6–50 fps
   >= 30 at 65,536 particles and 8 substeps per frame), though the spec states
   it for the RTX 3050, which still has to be measured.
3. **CK's saving shows up as frame rate:** with CK the viewer holds the
   50 Hz refresh on both 65,536-particle scenes; with Q it drops to 47.4 fps
   (`uniform`) and 39.6 fps (`clustered`).
