# CI

Workflow: `.github/workflows/ci.yml`. Branch flow is feature -> `dev` -> `main`.
It runs on pushes to `main` and `dev`, on every pull request, and on manual
dispatch. A newer run on the same ref cancels the older one.

## What it checks
Three jobs, all using the `ci` preset (Release, fetched pinned dependencies only,
warnings as errors):

| Job | Runner | Compiler |
|---|---|---|
| Linux / GCC 14 | ubuntu-24.04 | `g++-14` |
| Linux / Clang 18 | ubuntu-24.04 | `clang++-18` with libstdc++ 14 |
| Windows / MSVC | windows-2022 | `cl` (VS 2022, via `ilammy/msvc-dev-cmd`) |

Each job: `cmake --preset ci`, `cmake --build --preset ci`,
`ctest --preset ci --output-on-failure`. The Linux jobs then run
`ckmpm --selftest --require-validation` on Mesa lavapipe (software Vulkan) with
the Khronos validation layers and synchronization validation, so a validation
error fails the job. The lavapipe ICD file is found with a glob
(`lvp_icd*.json`) because its name differs between distributions; zero matches
fails the job (it never falls back to another driver), several matches prefer
the host architecture. A diagnostics step prints the installed Mesa and
validation-layer packages, the ICD/layer directories and `vulkaninfo --summary`
before the selftest, since Ubuntu 24.04 ships older versions than a dev machine.
Jobs have timeouts (40 min Linux, 60 min Windows).

## What it cannot check
- Windows has no GPU on hosted runners, so the Windows job builds and runs the
  unit tests only; the GPU selftest never runs there.
- Lavapipe is a CPU implementation of Vulkan. It validates API usage, layouts,
  synchronization and shader correctness, not performance, subgroup/occupancy
  behaviour or driver quirks of Intel Iris Xe and RTX 3050 Laptop GPUs. All
  timings in `docs/results/` come from real hardware.
- The viewer (`ckmpm --frames N`) needs a display and is not run.
- The release archives are built by the separate release workflow on tags (see
  `docs/methods/release.md`), not by CI; `make package` builds them locally.
- Not yet verified on a real runner: the workflow was checked with actionlint
  and by running the same commands locally, but first run is on GitHub. If
  lavapipe turns out to lack a feature the selftest needs, record it here and
  relax only that job's requirement.

## Shader compiler
Linux installs `glslang-tools` (`glslangValidator`), so glslang is not built
from source. The Windows runner has no shader compiler, so `cmake/Shaders.cmake`
falls back to building glslang; its sources are covered by the cache below.

## Cache design
Cached paths: `build/ci/_deps/*-src` and `build/ci/_deps/*-subbuild`.

- `*-src` are the fetched dependency checkouts. `*-subbuild` are FetchContent's
  tiny download projects; their stamp files are what tells CMake "already
  downloaded". `*-src` alone is not enough: without the stamps FetchContent
  deletes and re-clones the source directory. Checked locally by restoring only
  these directories into an empty `build/ci` with the network disabled
  (`unshare -rn`): configure succeeds; without them it fails to reach GitHub.
- `*-build` (compiled objects) is deliberately not cached. It depends on the
  compiler and flags, and Ninja treats outputs as dirty without the parent
  `.ninja_log`, so restoring them would not save time and could mix compilers.
- Key: `deps-<OS>-<compiler>-<hash of cmake/Dependencies.cmake and
  cmake/Shaders.cmake>`. Each job has its own cache; changing a pin (or the
  glslang pin) misses the cache and refetches. There is no `restore-keys`
  fallback, so a stale set is never reused with new pins.
- The sub-build directories record absolute paths. That is fine because the
  checkout path on a runner is stable; it would not be portable between
  machines.
