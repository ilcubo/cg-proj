# CLAUDE.md

## Project
2110479 Computer Graphics term project. A reduced reproduction of **CK-MPM**
(Liu, Wang, Li, ACM TOG 44(4), 2025) against quadratic MLS-MPM: 3D, Vulkan
compute, C++23, targeting Intel Iris Xe and RTX 3050 Laptop, Windows + Linux.
Only the finished project is submitted.

Research question (spec §1, verbatim):

> **On laptop GPUs (Intel Iris Xe, RTX 3050 Laptop), how much simulation time does
> CK-MPM save over quadratic MLS-MPM at matched resolution, and what does it cost
> or gain in accuracy? Because the fastest particle-to-grid (P2G) strategy
> changes with scene, GPU and kernel, we also ask how close a selector that
> briefly times each strategy at start-up comes to the best fixed strategy, and
> how long a run must be to repay its cost.**

Full design: `docs/target/specs/2026-12-04-ck-mpm-vulkan-design.md`.

## Docs rule (important)
- `docs/target/` = **what we aim for**: proposal, specs, plans, course template.
  Change only when the target changes. Never put results here.
- `docs/methods/` = **how we actually implemented things**: equations as
  implemented, design decisions, deviations from target with the reason.
- `docs/results/` = **measured results**: one file or dir per experiment with
  date, commit, GPU/OS/driver, command, raw data path, table.
- Log all AI help in `docs/ai-use-log.md` (with the human check/correction).

## Build and run
Setup per platform (packages, Windows steps, clangd): `README.md`.
Makefile shortcuts (`PRESET ?= debug`, build dir `build/<preset>`):

| Command | Does |
|---|---|
| `make configure` | `cmake --preset $(PRESET)` |
| `make build` | build with `PRESET` (default target; configures first if needed) |
| `make release` | `PRESET=release` build |
| `make run ARGS="..."` | build, then run `ckmpm` with `ARGS` |
| `make selftest` | `ckmpm --selftest` (headless GPU check) |
| `make test` | ctest |
| `make lsp` | refresh `compile_commands.json` |
| `make format` | clang-format, pinned version (`pre-commit run clang-format --all-files`) |
| `make hooks` | install the git hooks (`pre-commit install`) |
| `make lint` | every hook on the whole tree (`pre-commit run --all-files`) |
| `make package` | release archive |
| `make clean` | remove build dir |

Presets: `debug`, `release`, `ci` (fetched deps only, warnings as errors),
`vs2022`. `CKMPM_USE_SYSTEM_DEPS` (use installed packages) defaults ON on Linux,
OFF on Windows (the Vulkan SDK's `/MD` libraries clash with our `/MT`).
Windows without make, from a VS 2022 Developer shell:
`cmake --preset debug`, `cmake --build --preset debug`, `ctest --preset debug`,
`build\debug\ckmpm.exe --selftest` (or open the folder with the `vs2022`
preset). Executable: `build/<preset>/ckmpm` for Ninja presets,
`build/vs2022/<Config>/ckmpm.exe` for `vs2022`. Compilers: GCC >= 14,
Clang >= 18, MSVC >= 19.40 (VS 2022 17.10).

Targets: `ckmpm_core` (static lib, all of `src/` except `app/main.cpp`),
`ckmpm`, `ckmpm_tests` (doctest). Deps are pinned in `cmake/Dependencies.cmake`.
Shaders: add to `ckmpm_add_shaders(...)` in `CMakeLists.txt`; use as
`ckmpm::shaders::<name>_<ext>` from `<ckmpm/shaders.hpp>`.

## Git hooks
One-time setup: `pipx install pre-commit` (or `pip install --user pre-commit`),
then `make hooks`. Commits run clang-format and clang-tidy (versions pinned in
`.pre-commit-config.yaml`, checks in `.clang-tidy`), actionlint and whitespace
checks; clang-tidy needs `compile_commands.json` (`make configure`). CI's
`Lint (pre-commit)` job enforces the same hooks on the whole tree, so fix findings rather
than bypassing with `--no-verify`.

## Development flow
Branch from `dev` (`feat/`, `fix/`, `exp/`, `docs/`), PR into `dev` (squash, CI +
hooks green), `dev` -> `main` only via a "Release vX.Y.Z" PR. Commit style
and release steps: `CONTRIBUTING.md`.

## Conventions
- C++23, namespace `ckmpm`.
- GLSL lives in `shaders/` and is embedded at build time.
- Debug builds run with Vulkan validation on. Sync validation misses
  shader-access hazards by default: `docs/methods/gpu-validation.md`.
- Swapchain is UNORM; render linear offscreen and encode before ImGui:
  `docs/methods/rendering.md`.
- Every GPU pass is wrapped in a timestamp scope.
- Simulation layout, pass order, how to add a pass/buffer/scene, lane
  ownership: `docs/methods/sim-base.md`. Equations: `docs/methods/mpm-equations.md`.
- No claims without numbers (record them in `docs/results/`).
- The CPU reference checks the GPU, not the other way round.
- No LICENSE file yet; do not add one.

## Reference
Prior 2D prototype at `~/Tmp/mpm_profile` (Rust/wgpu): reference for benchmark
protocols and findings, not code to copy.
