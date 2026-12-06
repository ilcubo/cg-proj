# CK-MPM vs quadratic MPM on laptop GPUs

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
> or gain in accuracy?**

## Status
- Done: project skeleton. Cross-platform build (CMake presets, pinned
  dependencies), CI on Linux and Windows, release packaging, the viewer shell
  (window, ImGui panel, per-pass GPU timers) and a headless GPU selftest.
- Done: the simulation base: equation spec
  ([`docs/methods/mpm-equations.md`](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/mpm-equations.md)),
  every MPM pass running on the GPU with per-pass timers, a headless `--run`
  mode with snapshots and JSON timings, and particles in the viewer. The
  passes are still placeholders (gravity only); see
  [`docs/methods/sim-base.md`](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/sim-base.md).
- In progress: the real MPM passes (quadratic MLS-MPM and CK-MPM kernels),
  the CPU reference, particle rendering.
- No performance or accuracy results yet. Measured results will be in
  [`docs/results/`](https://github.com/ilcubo/cg-proj/tree/main/docs/results).

## Contents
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
      [--fullscreen] [--scene <name>] [--kernel q|ck] [--cells <n>]
ckmpm --selftest [--adapter <name>] [--require-validation]
ckmpm --run [--kernel q|ck] [--strategy glink|gcoop|gcser|satom|select] [--coop-width <n>] [--scene block]
            [--cells <n>] [--steps <n>] [--warmup <n>] [--check] [--check-every <n>]
            [--dump <file.ckps>] [--bench <file.json>] [--no-pass-timers]
            [--trace <file.csv> [--trace-every <n>]]
            [--record <dir> [--record-fps <n>] [--record-size WxH]]
```

`--steps`, `--warmup`, `--check`, `--check-every`, `--dump`, `--bench`,
`--trace`, `--trace-every`, `--record` and `--no-pass-timers` need `--run`
(`--record-fps` and `--record-size` need `--record`); `--frames`,
`--exercise-window` and `--fullscreen` are viewer-only; `--cells` works for
`--run` and the viewer, not `--selftest`. Anything else is rejected (exit 2) rather than silently ignored.

| Option | Effect |
|---|---|
| (none) | open the viewer |
| `--selftest` | headless GPU check: run a compute pass and a short simulation (compared with the CPU), print device, driver, pass time and validation error count, then exit |
| `--run` | headless simulation run: `--steps` substeps (default 100), recorded in batches of 16 and resubmitted; prints GPU ms per pass and per substep. Never renders |
| `--kernel q\|ck` | quadratic B-spline (default) or compact kernel (two staggered grids) |
| `--strategy glink\|gcoop\|gcser\|satom` | P2G strategy: `glink` (linked-list gather, default), `gcoop` (contiguous bins + cooperative workgroup reduction), `gcser` (G-coop's contiguous bins, one thread per node; ablation), `satom` (particle scatter with `VK_EXT_shader_atomic_float` `shaderBufferFloat32AtomicAdd`; errors if unsupported), `select` (`--run` only: time G-link, G-coop 16/32 and S-atom if supported at start-up and keep the fastest; prints each candidate's time and the overhead, also in `--bench` JSON as `selection`; `docs/methods/p2g-strategies.md` §7) |
| `--coop-width <n>` | G-coop threads per grid node: 8, 16, 32, 64 or 128 (default 16 for CK, 32 for Q); needs `--strategy gcoop` (viewer and `--run`) |
| `--scene <name>` | initial particles; `block` (default), `jelly`, `cantilever`, `cantilever-small`, `uniform`, `clustered`, `jelly-wall`, `jelly-collide` (`docs/methods/scenes.md`) |
| `--cells <n>` | grid cells per axis for `--run` and the viewer (default 32) |
| `--steps <n>` | substeps to run and time (default 100) |
| `--warmup <n>` | un-timed warm-up substeps before resetting to the initial state and timing (default 0) |
| `--check` | also run the double-precision CPU reference (`CpuReference`) and print the spec §8 errors (position RMSE, velocity L2, F Frobenius) at the end; exit 1 if out of tolerance |
| `--check-every <n>` | imply `--check` and compare GPU against `CpuReference` every `n` steps (plus the final step), printing one line per checkpoint and the first violating step |
| `--trace <file.csv>` | write one CSV row every `--trace-every` steps (default 100, plus step 0 and the final step): energies, vertical extent, min det F, `min_wall_gap_m` (smallest particle-to-wall distance), `grid_mass_rel_err` (summed grid mass vs particle mass, worst grid), and `tip_dy_m`, the mean y displacement of the particle layer with the largest initial x (the beam tip in `cantilever*`). With `--check-every`, adds the CPU reference's energies and tip displacement |
| `--trace-every <n>` | sampling interval for `--trace` (needs `--trace`) |
| `--record <dir>` | write the run as numbered PPM frames `<dir>/frame_00000.ppm`, ... (step 0, then one every 1 / `--record-fps` s of simulated time): the viewer's default camera and colours, no UI. Rendered offscreen between batches (outside the timers), so it needs no window. It still slows the simulation passes (Iris Xe, `jelly`, 5000 steps: `ms/substep` 0.228 -> 0.243–0.252), so time runs without it Frames are uncompressed (2.8 MB at 1280x720); turn them into a video with ffmpeg, see [Recording a video](#recording-a-video) |
| `--record-fps <n>` | frames per simulated second (default 30): one frame every round(1 / (n dt)) steps, so playing at `n` fps is real time; the exact rate is printed |
| `--record-size WxH` | frame size (default `1280x720`; W and H even, 16 to 8192) |
| `--dump <file.ckps>` | write the final particle state (format: `docs/methods/sim-base.md`) |
| `--bench <file.json>` | write device, driver, settings and per-pass timings as JSON |
| `--no-pass-timers` | time only whole batches: no timestamps between passes, so `ms/substep` is not inflated by them (per-pass times are then not reported; JSON `"pass_timers": false`) |
| `--adapter <name>` | use the GPU whose name contains `<name>` (case-insensitive), e.g. `--adapter nvidia`, `--adapter iris`. Default: discrete over integrated over software |
| `--require-validation` | turn on the Vulkan validation layers (also in Release builds) and fail if they or `VK_EXT_debug_utils` are missing. Debug builds enable validation anyway when it is installed |
| `--frames <n>` | viewer: render `n` frames, then exit (for scripted checks); prints the swapchain size, scene, frame interval and mean GPU ms per scope |
| `--fullscreen` | viewer: open the window fullscreen on the focused monitor |
| `--exercise-window` | viewer: resize, maximize and minimize the window on its own (for testing swapchain recreation) |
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


Viewer panel: device and driver, validation state and error count, frame
interval and FPS, a table of GPU pass timings (average and last, from
timestamp queries), swapchain size, and a present-mode selector (FIFO = vsync;
MAILBOX / IMMEDIATE for unthrottled timing). The simulation itself is not in
the viewer yet.

## Project layout

| Path | Contents |
|---|---|
| `src/app/` | `main.cpp` and the command-line parser |
| `src/gpu/` | Vulkan context (instance, device, VMA), GPU timers, the selftest |
| `src/viewer/` | SDL3 window, swapchain, ImGui layer, render loop |
| `shaders/` | GLSL compute/graphics shaders, compiled to SPIR-V and embedded at build time |
| `tests/` | doctest unit tests (`ckmpm_tests`) |
| `cmake/` | dependency pins, warnings, shader embedding, packaging |
| `scripts/` | helper scripts (the clang-tidy hook) |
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
