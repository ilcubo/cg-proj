# CI

Workflow: `.github/workflows/ci.yml`. Branch flow is feature -> `dev` -> `main`.
It runs on pushes to `main` and `dev`, on every pull request, and on manual
dispatch. A newer run on the same ref cancels the older one.

## What it checks
Four jobs. Three build jobs use the `ci` preset (Release, fetched pinned
dependencies only, warnings as errors):

| Job | Runner | Compiler |
|---|---|---|
| Linux / GCC 14 | ubuntu-24.04 | `g++-14` |
| Linux / Clang 18 | ubuntu-24.04 | `clang++-18` with libstdc++ 14 |
| Windows / MSVC | windows-2022 | `cl` (VS 2022, via `ilammy/msvc-dev-cmd`) |

Each job: `cmake --preset ci`, `cmake --build --preset ci`,
`ctest --preset ci --output-on-failure`. The Linux jobs then run
`ckmpm --selftest --require-validation` on Mesa lavapipe (software Vulkan) with
the Khronos validation layers and synchronization validation, so a validation
error fails the job. The Windows job runs `build/ci/ckmpm.exe --selftest` as a
smoke test (PowerShell): exit 0 (passed) or 3 (no Vulkan loader or device,
expected on a runner without a GPU) is accepted and the step prints which one
it was; any other code (1 wrong data or validation errors, 2 CLI error, a crash)
fails the job. This proves the static `/MT` executable starts and fails cleanly. The lavapipe ICD file is found with a glob
(`lvp_icd*.json`) because its name differs between distributions; zero matches
fails the job (it never falls back to another driver), several matches prefer
the host architecture. A diagnostics step prints the installed Mesa and
validation-layer packages, the ICD/layer directories and `vulkaninfo --summary`
before the selftest, since Ubuntu 24.04 ships older versions than a dev machine.
Jobs have timeouts (40 min Linux, 60 min Windows).

The fourth job, **Lint (pre-commit)** (ubuntu-24.04, `gcc-14`/`g++-14`, 20 min
timeout), runs the same hooks as a local commit (`.pre-commit-config.yaml`) on
the whole tree: clang-format and clang-tidy 22.1.8 (checks in `.clang-tidy`),
actionlint (with the runner's shellcheck, so shell snippets in workflows are
checked too), and whitespace / end-of-file / YAML / large-file / line-ending /
merge-marker checks. It only configures (`cmake --preset debug
-DCKMPM_USE_SYSTEM_DEPS=OFF`): `compile_commands.json` and the generated
`<ckmpm/shaders.hpp>` are written at configure time, so nothing is compiled.
`g++-14` is installed so clang-tidy parses against libstdc++ 14 (`std::expected`,
`std::print`). A step fails the job if either file is missing, because the
clang-tidy hook only skips (exit 0) without a database. It then runs
`pipx run pre-commit run --all-files --show-diff-on-failure`. Caches:
`~/.cache/pre-commit` (hook environments, keyed on the config file's hash) and
`build/debug/_deps/*-src` / `*-subbuild` (same design as below).

## What it cannot check
- Windows has no GPU on hosted runners, so the Windows job cannot run the GPU
  selftest for real; it only checks that `ckmpm.exe --selftest` exits 0 or 3
  (see above).
- Lavapipe is a CPU implementation of Vulkan. It validates API usage, layouts,
  synchronization and shader correctness, not performance, subgroup/occupancy
  behaviour or driver quirks of Intel Iris Xe and RTX 3050 Laptop GPUs. All
  timings in `docs/results/` come from real hardware.
- The viewer (`ckmpm --frames N`) needs a display and is not run.
- The release archives are built by the separate release workflow on tags (see
  `docs/methods/release.md`), not by CI; `make package` builds them locally.
- Not yet verified on a real runner: the workflow was checked with actionlint
  and by running the same commands locally, but first run is on GitHub. The
  lint job in particular was tested locally against GCC 16's libstdc++, not
  libstdc++ 14 as on the runner, so clang-tidy may report something new there. If
  lavapipe turns out to lack a feature the selftest needs, record it here and
  relax only that job's requirement.

## Shader compiler
Linux installs `glslang-tools` (`glslangValidator`), so glslang is not built
from source. The Windows runner has no shader compiler, so `cmake/Shaders.cmake`
falls back to building glslang; its sources are covered by the cache below.

## Cache design
Cached paths: `build/ci/_deps/*-src` and `build/ci/_deps/*-subbuild` (the lint
job caches the same under `build/debug/`, with its own key).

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
