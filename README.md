# CK-MPM vs Quadratic MPM on Laptop GPUs: Speed, Accuracy, and Choosing the P2G Strategy

A 3D Material Point Method (MPM) simulator and viewer written in C++23 with raw
Vulkan compute. It reproduces, in reduced form, **CK-MPM** (Liu, Wang, Li,
*CK-MPM: A Compact-Kernel Material Point Method*, ACM TOG 44(4), SIGGRAPH 2025,
[doi:10.1145/3731155](https://doi.org/10.1145/3731155); authors' code:
[Simulation-Intelligence/CK-MPM](https://github.com/Simulation-Intelligence/CK-MPM))
and compares it with quadratic B-spline MLS-MPM on laptop GPUs (Intel Iris Xe,
RTX 3050 Laptop), on Windows and Linux. Term project for 2110479 Computer
Graphics.

Research question
([design spec §1](https://github.com/ilcubo/cg-proj/blob/main/docs/target/specs/2026-12-04-ck-mpm-vulkan-design.md)):

> **On laptop GPUs (Intel Iris Xe, RTX 3050 Laptop), how much simulation time does
> CK-MPM save over quadratic MLS-MPM at matched resolution, and what does it cost
> or gain in accuracy? Because the fastest particle-to-grid (P2G) strategy
> changes with scene, GPU and kernel, we also ask how close a selector that
> briefly times each strategy at start-up comes to the best fixed strategy, and
> how long a run must be to repay its cost.**

## Status
Measured on both target GPUs. Against the spec's success criteria
([design spec §9](https://github.com/ilcubo/cg-proj/blob/main/docs/target/specs/2026-12-04-ck-mpm-vulkan-design.md)):

| Criterion | Minimum | Stretch |
|---|---|---|
| CK vs Q, same strategy | **met** on both GPUs at 64^3 (G-link: 19.3–24.1 % lower Iris Xe, 13.4–33.5 % RTX 3050) | **met**: up to 1.96x (RTX 3050), 1.48x (Iris Xe) under G-link; at each kernel's best plain strategy, CK wins small and clustered scenes (1.12–1.87x Iris Xe, 1.19–1.37x RTX 3050) while Q wins `uniform` (32^3–128^3) and Iris 128^3 |
| P2G strategy vs G-link | **met** on both GPUs (best 2.74x RTX 3050, 2.01x Iris Xe) | **partly**: selector within 5 % of best fixed candidate in 10/12 Iris Xe and 12/16 RTX 3050 cases, only for long runs (>= 2,847 GPU substeps Iris Xe, >= 3,904 RTX 3050); misses dynamic scenes (`jelly@32` RTX, `block@32` Q Iris) and `uniform@128` Q (RTX) |
| GPU vs CPU | **met** on both GPUs, both kernels | **met** on both GPUs (every step of the 500-step beam) |
| Physical accuracy | **met**: cantilever error for Q and CK under refinement | CK error < Q at equal Δx: **met**; lower energy diffusion: **mixed** (less drift in the cantilever at 32^3 and 64^3, more loss in impacts) |
| Validity | **met**: mass error <= 1.43e-6, no NaN, det F > 0; S-atom-fx bitwise reproducible with 0 overflows | — |
| Real-time viewer | **met**: 53–143 fps at 1080p on RTX 3050 *(measured before the grid-placement fix; conservative lower bound)* | 60 fps: **met** with S-atom (`clustered` Q 138.5 fps, RTX 3050, pre-fix lower bound); 262,144 particles: **partly**, >= 30 fps only on `clustered` with S-atom (37.6–43.1 fps, pre-fix lower bound), `uniform` <= 22.4 fps |
| Delivery | **met**: both GPUs run, one-command build; 0 validation errors in debug runs on both GPUs | — |

What works:
- **Both methods on the GPU:** quadratic MLS-MPM (Q) and CK-MPM (CK, two
  staggered grids), compressible neo-Hookean elasticity, slip walls, a pinned plane for
  the cantilever, and opt-in fused CK grid dispatch (`--fuse-grids`). Equations as implemented:
  [`docs/methods/mpm-equations.md`](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/mpm-equations.md).
- **Five P2G strategies** (G-link, G-coop at widths 8–128, G-cser, S-atom with
  float atomics, and bitwise-reproducible S-atom-fx with int32 fixed-point
  atomics in subgroup-merged and direct variants) and an init-time selector
  (`--strategy select`), plus NVIDIA-only dedicated grid memory (`docs/methods/gpu-memory.md`):
  [`docs/methods/p2g-strategies.md`](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/p2g-strategies.md).
- **Checks:** a double-precision CPU reference (`--check`), a GPU selftest,
  unit tests, and a one-step cross-check against the authors' Python demo.
- **Viewer** with scene, kernel and present-mode controls and per-pass GPU
  timers; **headless runs** with JSON timings, energy traces, snapshots and
  video frames (`--record`).
- **Benchmark scripts** (`scripts/bench/`) with randomized paired blocks and
  a report generator.

## Results at a glance
Every number below comes from a directory in
[`docs/results/`](https://github.com/ilcubo/cg-proj/tree/main/docs/results), which has the date, commit, GPU, driver,
command and raw data. Absolute times can drift 5–10 % across sessions on both
laptops while within-run block medians agree to ±2 %, so all ratios below are
computed within one session.

**Speed: CK vs Q at matched resolution** (Q / CK time ratio, median GPU
ms/substep with `--no-pass-timers`, n = 5; > 1 means CK is faster):

| Case | Iris, same strategy (G-link) | Iris, each at best plain | RTX, same strategy (G-link) | RTX, each at best plain |
|---|---:|---:|---:|---:|
| `block`, 32^3 (6,480) | 1.35x | 1.87x (1.93x fused) | 1.54x | 1.31x (1.41x fused) |
| `clustered`, 32^3 (16,384) | 1.48x | 1.54x | 1.96x | 1.37x |
| `jelly`, 32^3 (4,096) | 1.31x | 1.80x | 1.45x | 0.95x (1.11x fused) |
| `uniform`, 32^3 (16,384) | 1.39x | 0.98x | 1.32x | 0.90x (0.92x fused) |
| `clustered`, 64^3 (65,536) | 1.32x | 1.12x (1.13x fused) | 1.50x | 1.27x (1.31x fused) |
| `uniform`, 64^3 (65,536) | 1.24x | 0.93x | 1.16x | 0.74x (0.76x fused) |
| `clustered`, 128^3 (262,144) | 1.15x | 0.86x | 1.22x | 1.19x |
| `uniform`, 128^3 (262,144) | 1.08x | 0.63x | 0.94x | 0.94x |

Sources: [Iris Xe final campaign](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-08-intel-iris-xe-linux-campaign),
[RTX 3050 final campaign](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-08-rtx3050-laptop-windows-final).
Under G-link, CK is faster in 15 of 16 cells (1.08–1.48x Iris Xe, 0.94–1.96x
RTX 3050). With each kernel at its best plain strategy, CK keeps its lead on
small and clustered scenes (except Iris 128^3), while Q overtakes CK on
`uniform` scenes (32^3–128^3) and Iris 128^3 because atomic scatter speeds up
Q's 27-node stencil more than CK's two 8-node grids while CK pays 2x grid
clear/update (and fixed-point dequantization) cost.

**P2G strategies, fusion, and GPU memory placement:**
- **Strategy choice matters on both GPUs:** on Iris Xe (no FP32 atomics),
  S-atom-fx wins all 16 case × kernel cells at 1.07–2.01x over G-link, with
  subgroup-merged winning `block`, `clustered` and `jelly`, and direct winning
  `uniform`. On the RTX 3050, S-atom-fx wins 7 cells, float S-atom wins 5, and
  G-link wins 4 (best vs G-link 1.00–2.74x).
- **NVIDIA dedicated grid memory** ([diagnosis](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-08-rtx3050-grid-placement),
  [method](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/gpu-memory.md)):
  suballocating the grid in VMA's first 32 MiB block slowed `p2g` and `g2p` up
  to 2x on RTX 3050; giving the grid its own `VkDeviceMemory` on NVIDIA cut
  `uniform` 64^3 Q S-atom-fx from 1.497 to 0.787 ms/substep (`p2g` 1.102 →
  0.495 ms, `g2p` 0.255 → 0.149 ms). Earlier RTX 3050 timing runs are marked
  superseded.
- **Fused CK grid dispatch (`--fuse-grids`):** paired per-block G-link savings
  reach +29.6 % (RTX) / +24.5 % (Iris) on `clustered` 32^3, +18.4 % / +16.6 %
  on `jelly` 32^3, and +15.3 % / +12.6 % on `block` 32^3, shrinking to <= 1.7 %
  at 128^3; faster strategies gain 0–3 % (except RTX `block` 32^3 S-atom-fx
  +8.2 %).

**Accuracy:**
- GPU matches the CPU reference on both GPUs (`block`, 2000 steps, spec §8
  tolerances), and at every one of 500 steps of the cantilever
  ([Iris beam check](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-06-beam-every-step),
  [RTX beam check](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-07-rtx3050-laptop-windows-gaps)).
- Cantilever vs beam theory: CK's deflection error is 2.4–3.3x smaller than
  Q's at the same grid; CK at 32^3 (8.7 %) beats Q at 64^3 (12.4 %)
  ([cantilever](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-05-cantilever)).
- Cost: CK loses more energy in impacts (first impact 14.7–17.6 % vs Q's
  9.8–15.3 %), and refining the grid closes that gap less for CK
  ([energy split](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-05-energy-split),
  [wall vs mirror](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-05-impact-wall-vs-mirror)).
- Grid mass error at most 1.43e-6 (limit 1e-4), det F > 0 everywhere
  ([validity](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-05-mass-error));
  S-atom-fx is bitwise reproducible across repeats, merged vs direct, and fused
  vs per-grid with 0 overflows across all 32 scene/grid/kernel checks.

**Viewer** (1080p, 64^3 scenes with 32,768–65,536 particles, 8 substeps/frame): 37.8–50.5 fps on Iris
Xe (50 Hz monitor), and on the RTX 3050 (144 Hz, **measured before the
grid-placement fix; conservative lower bounds**) 53–143 fps with G-link
([viewer](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-05-viewer-1080p)),
117.5–143.7 fps with S-atom, and 8.8–43.1 fps with 262,144 particles at 128^3
([RTX 3050 gaps](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-07-rtx3050-laptop-windows-gaps)).

**Selector** (5 candidates on Iris Xe, 6 on RTX 3050; plain candidates only,
excluding `--fuse-grids`): within 5 % of the best fixed candidate in **10/12**
Iris Xe cases (break-even 2,847–22,881 GPU / 3,721–29,981 wall substeps;
`select` vs fixed run of its own pick 0.96–1.07x;
[Iris selector](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-08-strategy-select-iris-xe))
and **12/16** RTX 3050 cases (break-even 3,904–15,608 GPU / 4,417–22,473 wall
substeps; `select` vs own pick 0.93–1.06x;
[RTX final](https://github.com/ilcubo/cg-proj/tree/main/docs/results/2026-12-08-rtx3050-laptop-windows-final)).
With dedicated grid memory the earlier RTX `block@32` CK miss is gone (0.957x);
remaining misses are dynamic scenes where start-up probes cannot see later
phases (`jelly@32` Q 1.137x / CK 1.167x on RTX, `block@32` Q 1.133x on Iris)
and `uniform@128` Q on RTX (1.126x).

## Contents
- [Results at a glance](#results-at-a-glance)
- [Platforms](#platforms)
- [Dependencies](#dependencies)
- [Getting started](#getting-started): [Linux](#linux), [Windows](#windows), [prebuilt releases](#prebuilt-releases)
- [Usage](#usage)
- [Project layout](#project-layout)
- [Development](#development)
- [Contributing](#contributing)
- [CI and releases](#ci-and-releases)
- [License](#license)

About links: links to files that ship in the release archive
(`THIRD_PARTY_LICENSES.md`, `docs/ai-use-log.md`) are relative; every other repository
file is linked on GitHub (`main` branch), so the links also work in the copy of
this README inside the archive.

## Platforms

| Platform | Toolchain | Notes |
|---|---|---|
| Windows 10/11 x64 | MSVC 19.40+ (Visual Studio 2022 17.10+) | static CRT (`/MT`) |
| Linux x86_64 | GCC 14+ or Clang 19+, with libstdc++ 14+ or libc++ 19+ | release binary needs glibc >= 2.35 |
| GPU | any driver with Vulkan 1.3 | `synchronization2`, `dynamicRendering`, `hostQueryReset`, timestamps |

Clang against an older libstdc++ (for example Ubuntu 22.04's libstdc++ 12) does
not work: the code uses `std::expected` and `std::print`.

## Dependencies
Libraries are fetched by CMake at the exact versions pinned in
[`cmake/Dependencies.cmake`](https://github.com/ilcubo/cg-proj/blob/main/cmake/Dependencies.cmake);
you do not install them. Licenses and notices:
[THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).

| Library | Version | Use | License |
|---|---|---|---|
| [Vulkan-Headers](https://github.com/KhronosGroup/Vulkan-Headers) | vulkan-sdk-1.4.363.0 | Vulkan API headers | Apache-2.0 OR MIT |
| [volk](https://github.com/zeux/volk) | vulkan-sdk-1.4.363.0 | loads the Vulkan loader at run time | MIT |
| [Vulkan Memory Allocator](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) | v3.5.0 | GPU memory allocation | MIT |
| [vk-bootstrap](https://github.com/charles-lunarg/vk-bootstrap) | v1.4.363 | instance, device, swapchain setup | MIT |
| [SDL3](https://github.com/libsdl-org/SDL) | release-3.4.22 | window and input (linked statically) | zlib |
| [GLM](https://github.com/g-truc/glm) | 1.0.3 | vector math | MIT |
| [Dear ImGui](https://github.com/ocornut/imgui) | v1.93.1 | viewer UI | MIT |
| Roboto Medium (from Dear ImGui `misc/fonts/Roboto-Medium.ttf`) | 2.001152 | embedded UI font | Apache-2.0 |
| [doctest](https://github.com/doctest/doctest) | v2.5.3 | unit tests (not shipped) | MIT |
| [glslang](https://github.com/KhronosGroup/glslang) | vulkan-sdk-1.4.363.0 | GLSL to SPIR-V, built only if no `glslc`/`glslangValidator` is installed (not shipped) | BSD-3-Clause and others |

The Vulkan loader is not linked: the program loads the system's loader at run
time, so you need a GPU driver with Vulkan 1.3.

What you install yourself: CMake >= 3.25, Ninja (or Visual Studio 2022), a
C++23 compiler, Git, and on Linux the SDL3 build headers below. Optional:
`glslc` or `glslangValidator` (saves building glslang), the Vulkan validation
layers (for development), Python with `pre-commit` (git hooks).

On Linux the `debug` preset uses installed packages for these libraries when it
finds them (`CKMPM_USE_SYSTEM_DEPS=ON`); `release` and `ci` always use the
fetched versions. On Windows `CKMPM_USE_SYSTEM_DEPS` defaults to `OFF` for every
preset: the Vulkan SDK ships SDL3, volk and GLM built against the dynamic CRT
(`/MD`), which does not link with our static CRT (`/MT`).

## Getting started

### Linux
**1. Prerequisites.** Compiler, build tools, and the headers SDL3 needs for its
video backends. SDL3 is built from source here, and without the X11, Wayland,
xkbcommon and libdecor headers the viewer fails at start with
`No available video device`. Add the GPU driver's Vulkan package and, for
development, the validation layers.

Ubuntu 24.04 / Debian (same list as CI):

```sh
sudo apt-get install g++-14 cmake ninja-build pkg-config glslang-tools git \
  libasound2-dev libpulse-dev libdbus-1-dev libudev-dev libdrm-dev libgbm-dev \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev \
  libxss-dev libxtst-dev libxkbcommon-dev libwayland-dev wayland-protocols \
  libdecor-0-dev libegl1-mesa-dev libgl1-mesa-dev
# Vulkan runtime: loader + Mesa drivers (Intel/AMD, and lavapipe); NVIDIA: the proprietary driver
sudo apt-get install libvulkan1 mesa-vulkan-drivers
# Optional, for development: validation layers and vulkaninfo
sudo apt-get install vulkan-validationlayers vulkan-tools
```

On Ubuntu 24.04 build with GCC 14 explicitly
(`CC=gcc-14 CXX=g++-14 make build` the first time, or export both), since the
default `g++` is 13.

Arch Linux:

```sh
sudo pacman -S --needed base-devel cmake ninja pkgconf glslang git \
  alsa-lib libpulse dbus systemd-libs libdrm mesa libglvnd \
  libx11 libxext libxrandr libxcursor libxfixes libxi libxss libxtst \
  libxkbcommon wayland wayland-protocols libdecor
# Vulkan runtime: loader + driver (vulkan-intel, vulkan-radeon or nvidia-utils);
# vulkan-swrast is lavapipe (software Vulkan, for headless checks)
sudo pacman -S --needed vulkan-icd-loader vulkan-intel
# Optional, for development: validation layers and vulkaninfo
sudo pacman -S --needed vulkan-validation-layers vulkan-tools
```

Other distributions: SDL's
[README-linux](https://github.com/libsdl-org/SDL/blob/release-3.4.22/docs/README-linux.md)
lists the equivalent packages.

**2. Clone, build, test.**

```sh
git clone https://github.com/ilcubo/cg-proj.git
cd cg-proj
make build        # debug build in build/debug (configures first)
make test         # unit tests (ctest)
make selftest     # headless GPU check: prints device, driver, timing, validation errors
make run          # open the viewer
```

`make release` builds the optimized `release` preset in `build/release`.
Without make: `cmake --preset debug && cmake --build --preset debug`,
`ctest --preset debug`, `build/debug/ckmpm --selftest`.

### Windows
**1. Prerequisites.**
- Visual Studio 2022 17.10 or newer (Build Tools are enough) with the
  **Desktop development with C++** workload. It includes MSVC, CMake and Ninja
  ("C++ CMake tools for Windows"). A separate CMake >= 3.25 and Ninja on `PATH`
  also work.
- [Git for Windows](https://git-scm.com/download/win).
- A GPU driver with Vulkan 1.3 (current Intel, NVIDIA and AMD drivers have it).
- Optional: the [LunarG Vulkan SDK](https://vulkan.lunarg.com/sdk/home) for the
  validation layers and `glslc` (otherwise glslang is built from source, which
  takes a few minutes the first time).
- Optional: Python 3, for the git hooks.

**2. Clone, build, test.** In an *x64 Native Tools Command Prompt for VS 2022*
or *Developer PowerShell for VS 2022* (the Ninja presets need `cl` on `PATH`;
make is not needed):

```bat
git clone https://github.com/ilcubo/cg-proj.git
cd cg-proj
cmake --preset debug
cmake --build --preset debug
ctest --preset debug
build\debug\ckmpm.exe --selftest
build\debug\ckmpm.exe
```

For an optimized build use `release` instead of `debug` in the first three
commands (executable `build\release\ckmpm.exe`). To use the Visual Studio IDE,
open the folder and pick the `vs2022` preset (executable
`build\vs2022\Debug\ckmpm.exe` or `build\vs2022\Release\ckmpm.exe`).

### Prebuilt releases
Tagged versions are on
[GitHub Releases](https://github.com/ilcubo/cg-proj/releases):
`ckmpm-<version>-windows-x64.zip` and `ckmpm-<version>-linux-x86_64.tar.gz`.
Each holds `bin/ckmpm[.exe]` (one self-contained executable: shaders embedded,
SDL3 static), this README, `THIRD_PARTY_LICENSES.md` and `docs/ai-use-log.md`.
Extract and run `bin/ckmpm` (Windows: `bin\ckmpm.exe`); start with
`bin/ckmpm --selftest` to check the GPU. You still need a Vulkan 1.3 driver;
the Linux build needs glibc >= 2.35 (Ubuntu 22.04 or newer).

## Usage

```
ckmpm [--adapter <name>] [--require-validation] [--frames <n>] [--exercise-window]
      [--exercise-ui] [--fullscreen] [--presentation] [--scene <name>] [--kernel q|ck]
      [--strategy glink|gcoop|gcser|satom|satomfx] [--coop-width <n>] [--cells <n>]
ckmpm --selftest [--adapter <name>] [--require-validation]
ckmpm --run [--kernel q|ck] [--strategy glink|gcoop|gcser|satom|satomfx|select] [--coop-width <n>] [--scene block]
            [--cells <n>] [--steps <n>] [--warmup <n>] [--check] [--check-every <n>]
            [--dump <file.ckps>] [--bench <file.json>] [--no-pass-timers] [--fuse-grids]
            [--renderdoc-capture]
            [--trace <file.csv> [--trace-every <n>]]
            [--record <dir> [--record-fps <n>] [--record-size WxH]]
```

`--steps`, `--warmup`, `--check`, `--check-every`, `--dump`, `--bench`,
`--trace`, `--trace-every`, `--record`, `--no-pass-timers`, `--fuse-grids` and
`--renderdoc-capture` need `--run`
(`--record-fps` and `--record-size` need `--record`); `--frames`,
`--exercise-window`, `--exercise-ui`, `--fullscreen` and `--presentation` are viewer-only; `--cells` works for
`--run` and the viewer, not `--selftest`. Anything else is rejected (exit 2) rather than silently ignored.

| Option | Effect |
|---|---|
| (none) | open the viewer |
| `--selftest` | headless GPU check: run a compute pass and a short simulation (compared with the CPU), print device, driver, pass time and validation error count, then exit |
| `--run` | headless simulation run: `--steps` substeps (default 100), recorded in batches of 16 and resubmitted; prints GPU ms per pass and per substep. Never renders |
| `--kernel q\|ck` | quadratic B-spline (default) or compact kernel (two staggered grids) |
| `--strategy glink\|gcoop\|gcser\|satom\|satomfx\|select` | P2G strategy: `glink` (linked-list gather, default), `gcoop` (contiguous bins + cooperative workgroup reduction), `gcser` (G-coop's contiguous bins, one thread per node; ablation), `satom` (particle scatter with `VK_EXT_shader_atomic_float` `shaderBufferFloat32AtomicAdd`; errors if unsupported), `satomfx` (S-atom with fixed-point int32 atomics: any GPU, bitwise reproducible; experiment, `docs/methods/p2g-strategies.md`), `select` (`--run` only: time G-link, G-coop 16/32, S-atom if supported and S-atom-fx (direct, and merged if supported) at start-up and keep the fastest; prints each candidate's time and the overhead, also in `--bench` JSON as `selection`; `docs/methods/p2g-strategies.md` §7) |
| `--coop-width <n>` | G-coop threads per grid node: 8, 16, 32, 64 or 128 (default 16 for CK, 32 for Q); needs `--strategy gcoop` (viewer and `--run`) |
| `--fx-scale-log2 <n>` | S-atom-fx fixed-point scale 2^n, n in [8, 28] (default 18: steps of 3.8e-6, range +-8192 per node component); needs `--strategy satomfx`. A run whose node sums come within 2x of the int32 range prints `fx_overflow` > 0 and fails |
| `--fx-no-subgroup` | S-atom-fx without the subgroup merge (one atomic per lane and node; identical results); needs `--strategy satomfx` |
| `--scene <name>` | initial particles; `block` (default), `jelly`, `cantilever`, `cantilever-small`, `uniform`, `clustered`, `jelly-wall`, `jelly-collide` (`docs/methods/scenes.md`) |
| `--cells <n>` | grid cells per axis for `--run` and the viewer (default 32) |
| `--steps <n>` | substeps to run and time (default 100) |
| `--warmup <n>` | un-timed warm-up substeps before resetting to the initial state and timing (default 0) |
| `--check` | also run the double-precision CPU reference (`CpuReference`) and print the spec §8 errors (position RMSE, velocity L2, F Frobenius) at the end; exit 1 if out of tolerance |
| `--check-every <n>` | imply `--check` and compare GPU against `CpuReference` every `n` steps (plus the final step), printing one line per checkpoint and the first violating step |
| `--trace <file.csv>` | write one CSV row every `--trace-every` steps (default 100, plus step 0 and the final step): energies, vertical extent, min det F, `min_wall_gap_m` (smallest particle-to-wall distance), `grid_mass_rel_err` (summed grid mass vs particle mass, worst grid), and `tip_dy_m`, the mean y displacement of the particle layer with the largest initial x (the beam tip in `cantilever*`). With `--check-every`, adds the CPU reference's energies and tip displacement |
| `--trace-every <n>` | sampling interval for `--trace` (needs `--trace`) |
| `--record <dir>` | write the run as numbered PPM frames `<dir>/frame_00000.ppm`, ... (step 0, then one every 1 / `--record-fps` s of simulated time): the viewer's default camera and colours, no UI. Rendered offscreen between batches (outside the timers), so it needs no window. It still slows the simulation passes (Iris Xe, `jelly`, 5000 steps: `ms/substep` 0.228 -> 0.243–0.252), so time runs without it. Frames are uncompressed (2.8 MB at 1280x720); turn them into a video with ffmpeg, see [Recording a video](#recording-a-video) |
| `--record-fps <n>` | frames per simulated second (default 30): one frame every round(1 / (n dt)) steps, so playing at `n` fps is real time; the exact rate is printed |
| `--record-size WxH` | frame size (default `1280x720`; W and H even, 16 to 8192) |
| `--dump <file.ckps>` | write the final particle state (format: `docs/methods/sim-base.md`) |
| `--bench <file.json>` | write device, driver, settings and per-pass timings as JSON |
| `--renderdoc-capture` | when started under RenderDoc (`renderdoccmd capture ...`), capture one extra batch of 16 substeps after warm-up through RenderDoc's in-app API, every pass labelled, then reset to the initial state (the measured run is unchanged). Needs no window. Exits 2 if RenderDoc is not loaded. See `docs/methods/gpu-validation.md` |
| `--no-pass-timers` | time only whole batches: no timestamps between passes, so `ms/substep` is not inflated by them (per-pass times are then not reported; JSON `"pass_timers": false`) |
| `--fuse-grids` | record CK's per-grid passes (`clear_grid`, gather `p2g`, `grid_update`) as one dispatch over both grids instead of one per grid, dropping the barrier between them; no effect on Q (one grid). Off by default; JSON `"fuse_grids"`. See `docs/methods/sim-base.md` |
| `--adapter <name>` | use the GPU whose name contains `<name>` (case-insensitive), e.g. `--adapter nvidia`, `--adapter iris`. Default: discrete over integrated over software |
| `--require-validation` | turn on the Vulkan validation layers (also in Release builds) and fail if they or `VK_EXT_debug_utils` are missing. Debug builds enable validation anyway when it is installed |
| `--frames <n>` | viewer: render `n` frames, then exit (for scripted checks); prints the swapchain size, scene, frame interval and mean GPU ms per scope |
| `--fullscreen` | viewer: open the window fullscreen on the focused monitor |
| `--presentation` | viewer: start in presentation mode (panel hidden, larger UI, summary overlay; `Tab` shows the panel) |
| `--exercise-ui` | viewer: drive the panel on its own (rebuilds with every kernel and strategy, live material changes, playback, presentation and help, one setup that must fail), then exit (with `--frames <n>`: once both are done); for testing with validation; `docs/methods/viewer-ui.md` |
| `--exercise-window` | viewer: resize, maximize and minimize the window on its own, then exit (for testing swapchain recreation) |
| `--headless` | only valid together with `--selftest` or `--run` |

Exit codes: 0 success, 1 failure (wrong selftest result, `--check` out of
tolerance, validation errors, runtime error), 2 bad command line or unknown scene, 3 setup failed (no window/video device, or no
usable Vulkan loader, device or validation setup).

### Recording a video

`--record` needs no display, so it also works over ssh or on a headless GPU
server. It only writes frames; encode them with [ffmpeg](https://ffmpeg.org)
(not bundled), using the same rate as `--record-fps`:

```sh
ckmpm --run --scene jelly --kernel ck --steps 5000 --no-pass-timers --record frames
ffmpeg -framerate 30 -i frames/frame_%05d.ppm -c:v libx264 -pix_fmt yuv420p -crf 18 jelly-ck.mp4
```

`--steps` sets the length: simulated seconds = steps x dt (`dt` is printed at
the start). Delete the frame directory afterwards; 5000 jelly steps at 30 fps
is 122 frames, about 320 MB.


### Viewer
The viewer runs the simulation live (8 substeps per frame by default), centred
in the free viewport area with method-tinted shaded sphere particles (blue Q,
orange CK) and a floor grid inside the domain box. Everything can be driven
from the left panel, so a demo needs no command line
([details and screenshots](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/viewer-ui.md)):
- **Scene and method** (1-frame rebuild scrim, restarts): Q / CK toggle,
  scene, grid size presets (`8–256`, invalid presets disabled per scene), P2G
  strategy (with inline meanings) and G-coop width. Failures keep the running
  simulation and show a plain error message.
- **Material and time step** (live, no restart): E, ν, ρ, gravity, CFL
  number or a fixed Δt, with "Reset to scene defaults".
- **Playback:** play / pause, single step, restart, substeps per frame (1–32).
- **Q vs CK & stats:** pinned Q blue / CK orange comparison bars and plain
  verdict sentence (`"CK is X% faster than Q"` / `"slower"`) once both kernels
  have 60 frames on the same setup, plus 0.5 s smoothed pass bars and a 5-row
  session log. Live timings include per-pass timestamps; benchmark numbers are
  in `docs/results/`.
- **View and device:** point size, auto-rotate, UI scale, fullscreen,
  present mode (FIFO = vsync), GPU, driver and validation error count.
- **Presentation mode** (`Tab` / `P`, or `--presentation`): hides the panel,
  enlarges the UI 1.5x, and overlays the active method badge and Q vs CK bars
  without covering the simulation.

Keys (`F1` shows them all): `Space` play / pause, `.` step, `R` restart, `K`
switch kernel, `1`–`8` scene (2-tap confirm if live material was customized),
`[` / `]` substeps, `C` reset camera, `A` auto-rotate, arrows orbit, `+` / `-`
zoom, `F11` fullscreen. Mouse: left-drag to orbit, wheel to zoom. The UI embeds
Roboto Medium and follows the display's scale (HiDPI). Command-line options set
the starting setup; `select` is `--run` only.

## Project layout

| Path | Contents |
|---|---|
| `src/app/` | `main.cpp`, the command-line parser, the headless `--run` driver |
| `src/gpu/` | Vulkan context (instance, device, VMA), buffers, compute pipelines, GPU timers, the selftest |
| `src/sim/` | simulation parameters, scenes, `GpuSimulator`, the CPU reference, error metrics, snapshots, the strategy selector |
| `src/viewer/` | SDL3 window, swapchain, ImGui layer, point renderer, camera, headless frame recorder, render loop |
| `shaders/` | GLSL compute/graphics shaders, compiled to SPIR-V and embedded at build time |
| `tests/` | doctest unit tests (`ckmpm_tests`) and test data |
| `cmake/` | dependency pins, warnings, shader embedding, packaging |
| `scripts/bench/` | benchmark runner (`run_bench.py`) and report generator (`report.py`) |
| `scripts/accuracy/` | cantilever, energy-split and compression-loss analysis of `--trace` output |
| `scripts/crosscheck/` | cross-check against the authors' Python demo |
| `scripts/renderdoc/` | list a RenderDoc capture's labelled passes, barriers and dispatch sizes (`list_actions.py`, runs in `qrenderdoc`, no display needed) |
| `third_party/renderdoc/` | RenderDoc's in-app API header (`renderdoc_app.h`, MIT), vendored |
| `scripts/` | snapshot tools (`ckps.py`, `compare_snapshots.py`) and the clang-tidy hook |
| `docs/target/` | what we aim for: proposal, design spec, plans, course template |
| `docs/methods/` | how it is actually implemented, with deviations from the target |
| `docs/results/` | measured results, one entry per experiment |
| `.github/` | CI and release workflows, PR templates |

## Development

### Make targets (Linux) and Windows equivalents
`PRESET` selects the CMake preset (default `debug`); the build directory is
`build/<preset>`. On Windows run the right-hand commands in a VS 2022 Developer
shell (`<p>` = preset name).

| Make | Does | Windows |
|---|---|---|
| `make build` | configure if needed, build | `cmake --preset <p>` then `cmake --build --preset <p>` |
| `make configure` | re-run configure, refresh `compile_commands.json` | `cmake --preset <p>` |
| `make release` | build the `release` preset | `cmake --preset release` then `cmake --build --preset release` |
| `make run ARGS="..."` | build and run `ckmpm` | `build\<p>\ckmpm.exe ...` |
| `make selftest` | `ckmpm --selftest` | `build\<p>\ckmpm.exe --selftest` |
| `make test` | unit tests | `ctest --preset <p>` |
| `make lsp` | link `compile_commands.json` into the repo root | see [Editor setup](#editor-setup-clangd) |
| `make format` | clang-format (pinned version) | `pre-commit run clang-format --all-files` |
| `make hooks` | install the git hooks | `pre-commit install` |
| `make lint` | every hook on the whole tree | `pre-commit run --all-files` |
| `make package` | release archive (`.tar.gz`) | after a `release` build: `cpack` in `build\release` (`.zip`) |
| `make clean` | delete `build/<preset>` | `rmdir /s /q build\<p>` |

### CMake presets

| Preset | Generator | Build type | Dependencies | Notes |
|---|---|---|---|---|
| `debug` | Ninja | Debug | installed when found (Linux), else fetched | validation on when installed |
| `release` | Ninja | Release | fetched | used for release archives |
| `ci` | Ninja | Release | fetched | warnings are errors |
| `vs2022` | Visual Studio 2022 | Debug/Release | fetched (Windows default) | Windows only, IDE use |

Each has matching build and test presets (`cmake --build --preset <p>`,
`ctest --preset <p>`).

### Editor setup (clangd)
`.clangd` reads `compile_commands.json` from the repository root.
- Linux: `make configure` (or any `make build` that configures) symlinks it
  from `build/<preset>/`.
- Windows: `make lsp` is not available, so nothing is linked. After
  `cmake --preset debug`, copy `build\debug\compile_commands.json` to the
  repository root (re-copy when files are added), or point your editor's clangd
  at the build directory (`--compile-commands-dir=build/debug`). Use a Ninja
  preset: the `vs2022` generator writes no `compile_commands.json`.

### Git hooks
One-time setup per clone (Linux and Windows):

```sh
pipx install pre-commit   # or: pip install --user pre-commit
make hooks                # or: pre-commit install
```

Each commit then runs the hooks in
[`.pre-commit-config.yaml`](https://github.com/ilcubo/cg-proj/blob/main/.pre-commit-config.yaml)
on the staged files: clang-format and clang-tidy at pinned versions, actionlint,
and whitespace/YAML/line-ending checks. clang-tidy needs `compile_commands.json`
(root or `build/debug/`) and is skipped without it. `make lint` (or
`pre-commit run --all-files`) checks the whole tree. CI runs the same hooks on
every push and pull request. Line endings are LF everywhere
([`.gitattributes`](https://github.com/ilcubo/cg-proj/blob/main/.gitattributes)),
also on Windows checkouts.

### Validation layers
Debug builds run with the Khronos validation layers and synchronization
validation when they are installed (Linux: `vulkan-validation-layers` /
`vulkan-validationlayers`; Windows: Vulkan SDK). `--require-validation` forces
them on and fails if they are missing. Sync validation does not catch every
missing compute barrier by default; see
[docs/methods/gpu-validation.md](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/gpu-validation.md)
for its limits, the extra setting that helps, and headless checks on lavapipe.

## Contributing
Branch from `dev` (`feat/`, `fix/`, `exp/`, `docs/`), open a PR into `dev`
using the PR template, keep CI and the hooks green, squash merge. `main` only
changes through `dev` -> `main` release PRs. Full flow, commit style and release
steps: [CONTRIBUTING.md](https://github.com/ilcubo/cg-proj/blob/main/CONTRIBUTING.md).

Docs rule: `docs/target/` is what we aim for, `docs/methods/` how we actually
did it, `docs/results/` what we measured (no claim without an entry there).
Every use of AI help is logged in [docs/ai-use-log.md](docs/ai-use-log.md) with
the human check or correction. Project rules for AI assistants:
[CLAUDE.md](https://github.com/ilcubo/cg-proj/blob/main/CLAUDE.md).

## CI and releases
- CI (GitHub Actions) builds the `ci` preset and runs the unit tests on Linux
  (GCC 14, Clang 19) and Windows (MSVC) for every push to `main`/`dev` and every
  pull request. Linux also runs `ckmpm --selftest --require-validation` on
  lavapipe (software Vulkan); Windows runners have no GPU, so there the selftest
  only has to exit cleanly (0 or 3). A `Lint (pre-commit)` job runs every hook.
  Details: [docs/methods/ci.md](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/ci.md).
- Releases: pushing a tag `vX.Y.Z` on `main` builds both archives and publishes
  a GitHub release. The tag without `v` and any `-suffix` must equal `VERSION`
  in `CMakeLists.txt`; a suffix (`v0.1.0-rc1`) makes a pre-release. Details:
  [docs/methods/release.md](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/release.md).

## License
The project license is not chosen yet. Third-party components and their
licenses: [THIRD_PARTY_LICENSES.md](THIRD_PARTY_LICENSES.md).
