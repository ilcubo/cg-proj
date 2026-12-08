# Viewer at 1080p: render vs simulation cost (Iris Xe)

> **Note (RTX 3050 rows):** the RTX 3050 viewer frame rates in this directory
> were measured before the NVIDIA dedicated-grid fix
> ([`2026-12-08-rtx3050-laptop-windows-final`](../2026-12-08-rtx3050-laptop-windows-final/),
> [`docs/methods/gpu-memory.md`](../../methods/gpu-memory.md)) and are
> conservative lower bounds.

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
   it for the RTX 3050, measured in the RTX 3050 section below.
3. **CK's saving shows up as frame rate:** with CK the viewer holds the
   50 Hz refresh on both 65,536-particle scenes; with Q it drops to 47.4 fps
   (`uniform`) and 39.6 fps (`clustered`).

## RTX 3050 Laptop (Windows), 2026-12-06

The spec states the real-time target for this GPU. Same command with
`--adapter 3050`, release `v1.0.0` (`1f63fcc`), NVIDIA 610.91 (Vulkan
1.4.341), Windows 11 10.0.26300, internal 1920x1080 display at **144 Hz**,
FIFO; swapchain 1920x1080 in all 6 runs; G-link (the viewer default).
Machine and power-mode caveat:
[`../2026-12-06-rtx3050-laptop-windows/`](../2026-12-06-rtx3050-laptop-windows/).
Raw data: [`viewer-rtx3050-windows.log`](viewer-rtx3050-windows.log)
(PowerShell's wrapper lines around stderr output removed).

| Scene (particles) | Kernel | Simulation / frame (ms) | Points render (ms) | ImGui (ms) | Frame interval (ms) | fps |
|---|---|---:|---:|---:|---:|---:|
| uniform (65,536) | Q | 6.15 | 0.111 | 0.013 | 7.03 | 142.2 (vsync) |
| uniform (65,536) | CK | 8.85 | 0.093 | 0.013 | 9.25 | 108.1 |
| clustered (65,536) | Q | 18.82 | 0.079 | 0.013 | 18.88 | 53.0 |
| clustered (65,536) | CK | 12.59 | 0.080 | 0.013 | 12.68 | 78.9 |
| jelly (32,768) | Q | 5.21 | 0.045 | 0.013 | 6.97 | 143.4 (vsync) |
| jelly (32,768) | CK | 4.27 | 0.045 | 0.013 | 6.97 | 143.4 (vsync) |

1. **Real-time target (>= 30 fps at 1080p, 65,536 particles, 8
   substeps/frame): met on the RTX 3050** for both kernels, 53.0–143.4 fps.
2. **Rendering stays cheap:** 0.045–0.111 ms for the points, under 2 % of a
   frame.
3. **CK is not faster on every scene here:** CK wins `clustered` (12.59 vs
   18.82 ms of simulation per frame, 1.49x) and `jelly` (4.27 vs 5.21 ms),
   but loses `uniform` (8.85 vs 6.15 ms; `p2g` 6.03 vs 3.78 ms). The scenes
   fall and settle while the viewer runs, so these are not the fixed-state
   benchmark numbers (there CK is 1.23x faster on `uniform@64` G-link); why
   the settling `uniform` scene favours Q on this GPU was not investigated.
