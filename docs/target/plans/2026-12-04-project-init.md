# Project Init Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Turn the tutorial-triangle repo into a cross-platform (Windows x64 + Linux x86_64) C++23/Vulkan project skeleton with docs layout, CLAUDE.md, one-command build, Makefile shortcuts, `compile_commands.json`, a headless GPU self-test, an ImGui window, CI and tagged releases — ready for the CK-MPM work.

**Architecture:** CMake (presets) fetches every dependency with pinned FetchContent (system packages allowed for local dev, never for CI/release). GLSL is compiled to SPIR-V at build time and **embedded into the binary**, so releases are a single executable with no shader paths. A small static library `ckmpm_core` holds all code; `ckmpm` (app) and `ckmpm_tests` (doctest) link it. A headless `--selftest` runs one compute pass with GPU timestamps and validation, so CI can verify Vulkan on Mesa lavapipe without a GPU.

**Tech Stack:** C++23, CMake ≥3.25 + Ninja, Vulkan 1.3 via volk + Vulkan-Headers, vk-bootstrap, VMA, SDL3 (static), glm, Dear ImGui (SDL3 + Vulkan backends, dynamic rendering), doctest, glslc/glslangValidator, GitHub Actions, CPack.

**Spec:** `docs/target/specs/2026-12-04-ck-mpm-vulkan-design.md`

## Global Constraints

- C++23 (`CMAKE_CXX_STANDARD 23`, required, no extensions). Only C++23 features supported by GCC 14, Clang 18 and MSVC 19.40 (VS 2022 17.10).
- Vulkan 1.3 required; `synchronization2` and `dynamicRendering` enabled. No link-time dependency on the Vulkan loader (volk loads it).
- Platforms: Windows x64 (MSVC, static CRT `/MT`) and Linux x86_64 (GCC 14 or Clang 18). 32-bit Windows is out of scope.
- Every third-party dependency pinned to an exact release tag (looked up with `git ls-remote --tags` at implementation time and written in `cmake/Dependencies.cmake`).
- Validation layers + synchronization validation on in Debug builds when installed; missing layers in Debug is a warning, not an error, except under `--require-validation`.
- Linux release must run on glibc ≥ 2.35 (built on ubuntu-22.04, `-static-libstdc++ -static-libgcc`).
- Release assets: `ckmpm-<version>-windows-x64.zip`, `ckmpm-<version>-linux-x86_64.tar.gz`.
- Docs layout: `docs/target/` = goals (proposal, specs, plans, course template); `docs/methods/` = how we actually did things; `docs/results/` = measured results; `docs/ai-use-log.md` = required AI-use log.

## Review Focus

1. **No Vulkan device / no driver** (e.g. CI runner, VM): `ckmpm --selftest` must exit nonzero with a one-line reason, not crash. → test step in Task 3.
2. **Validation layer absent on a dev machine (common on Windows without the SDK)**: Debug app still runs and logs a warning. → test step in Task 3.
3. **Window resize / minimize (zero-size swapchain)**: viewer must not crash or spin on `VK_ERROR_OUT_OF_DATE_KHR` or 0×0 extent. → manual check in Task 4.
4. **Fresh clone with no system packages** (Windows, Ubuntu): `cmake --preset release && cmake --build --preset release` must succeed with only CMake, Ninja/MSVC, and a shader compiler (or none — glslang is fetched as fallback). → CI in Task 6 uses fetch-only mode.
5. **Running the extracted release from any working directory**: no relative asset paths. → Task 7 runs the extracted binary from `/tmp`.

---

### Task 1: Docs layout, CLAUDE.md, README

**Files:**
- Create: `CLAUDE.md`, `docs/methods/README.md`, `docs/results/README.md`, `docs/ai-use-log.md`, `docs/target/README.md`
- Modify: `README.md`, `.gitignore`
- Already moved (uncommitted): `docs/target/proposal-original.md`, `docs/target/course-template-2026.pdf`, `docs/target/specs/…design.md`, this plan

- [ ] **Step 1: Write `CLAUDE.md`** containing, in short sections:
  - Project: 2110479 CG term project; reduced CK-MPM (Liu, Wang, Li, TOG 44(4) 2025) vs quadratic MLS-MPM, 3D, Vulkan compute, Iris Xe + RTX 3050, Windows + Linux. Research question verbatim from spec §1. Only the finished project is submitted.
  - Docs rule: **`docs/target/` is what we aim for** (proposal, specs, plans, course template — change only when the target changes); **`docs/methods/` records how we actually implemented things** (equations as implemented, design decisions, deviations from target with reason); **`docs/results/` records measured results** (one file or dir per experiment: date, commit, GPU/OS/driver, command, raw data path, table). Never put results in `docs/target/`. Log AI help in `docs/ai-use-log.md`.
  - Build/run: the Makefile targets from Task 2 and the raw `cmake --preset` equivalents (Windows without make).
  - Conventions: C++23, namespace `ckmpm`, GLSL in `shaders/` embedded at build, Debug = validation on, every GPU pass wrapped in a timestamp scope, no claims without numbers, CPU reference checks GPU.
  - Prior 2D prototype at `~/Tmp/mpm_profile` (Rust/wgpu) — reference for protocols and findings, not code to copy.
- [ ] **Step 2: Write the three small READMEs** (`docs/target`, `docs/methods`, `docs/results`) each stating the folder's rule in 2–3 lines; `docs/ai-use-log.md` with a table header `| Date | Who | Tool | Used for | Human check / correction |` and a first row for this setup session.
- [ ] **Step 3: Rewrite `README.md`**: one-paragraph project summary, requirements (CMake ≥3.25, Ninja or VS 2022, a C++23 compiler, GPU driver with Vulkan 1.3; optional Vulkan SDK for validation), one-command build per OS, run commands, link to `CLAUDE.md` docs rule.
- [ ] **Step 4: `.gitignore`**: `build/`, `out/`, `/compile_commands.json`, `.cache/`, `.vscode/`, `*.spv`.
- [ ] **Step 5: Commit** — `docs: add project context, docs layout and CLAUDE.md`

### Task 2: CMake build, dependencies, shader embedding, presets, Makefile, compile_commands

**Files:**
- Replace: `CMakeLists.txt`, `CMakePresets.json`
- Create: `cmake/Dependencies.cmake`, `cmake/Shaders.cmake`, `cmake/CompilerWarnings.cmake`, `Makefile`, `.clang-format`, `.clangd`
- Create: `src/app/main.cpp`, `src/app/cli.hpp`, `src/app/cli.cpp`, `shaders/selftest.comp`, `tests/test_main.cpp`, `tests/test_cli.cpp`
- Delete: `src/application.cpp`, `src/application.h`, `src/main.cpp`, `src/utils.*`, `src/shaders/` (tutorial code; stays in git history)

**Interfaces:**
- Produces: targets `ckmpm_core` (static lib, all of `src/` except `app/main.cpp`), `ckmpm` (exe), `ckmpm_tests` (doctest, registered with CTest).
- Produces: CMake function `ckmpm_add_shaders(TARGET <tgt> SOURCES <files...>)` → generates `${CMAKE_BINARY_DIR}/generated/ckmpm/shaders.hpp` declaring, per shader `foo.comp`, `namespace ckmpm::shaders { extern const std::span<const uint32_t> foo_comp; }` plus a `.cpp` with the data.
- Produces: `struct ckmpm::Options { bool selftest=false; bool headless=false; bool require_validation=false; std::optional<std::string> adapter; };` and `std::expected<Options, std::string> ckmpm::parse_cli(std::span<const std::string_view> args);` in `src/app/cli.hpp`.

- [ ] **Step 1: Write failing tests** `tests/test_cli.cpp`:
  - `parse_cli({})` → ok, all defaults.
  - `parse_cli({"--selftest"})` → `selftest==true`, `headless==true` (selftest implies headless).
  - `parse_cli({"--adapter","RTX"})` → `adapter=="RTX"`.
  - `parse_cli({"--adapter"})` → error containing `"--adapter"`.
  - `parse_cli({"--bogus"})` → error containing `"--bogus"`.
- [ ] **Step 2: `cmake/Dependencies.cmake`** — FetchContent with `SYSTEM` and `FIND_PACKAGE_ARGS` for: Vulkan-Headers, volk, VulkanMemoryAllocator, vk-bootstrap, SDL3 (`SDL_STATIC ON`, `SDL_SHARED OFF`, `SDL_TEST_LIBRARY OFF`), glm, doctest; imgui fetched as source and wrapped in an `imgui` static target with `imgui_impl_sdl3.cpp` + `imgui_impl_vulkan.cpp` and `IMGUI_IMPL_VULKAN_USE_VOLK` defined. Option `CKMPM_USE_SYSTEM_DEPS` (default ON locally) sets `FETCHCONTENT_TRY_FIND_PACKAGE_MODE` to `OPT_IN` vs `NEVER`.
- [ ] **Step 3: `cmake/Shaders.cmake`** — `find_program(glslc)` then `glslangValidator`; if neither, FetchContent glslang (`ENABLE_GLSLANG_BINARIES ON`, tests off) and use its `glslang-standalone` target. Compile each shader to SPIR-V targeting `vulkan1.3` with `-g` in Debug, `-O` in Release; embed via a CMake script (`file(READ … HEX)` → `uint32_t` array) into the generated `.cpp` described above; rebuild on shader change (`DEPENDS`).
- [ ] **Step 4: `CMakeLists.txt`** — `cmake_minimum_required(3.25)`, project `ckmpm` with version `0.1.0`, C++23, `CMAKE_EXPORT_COMPILE_COMMANDS ON`, `CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"`, warnings via `CompilerWarnings.cmake` (`/W4 /permissive-` ; `-Wall -Wextra -Wpedantic -Wshadow -Wconversion` for our targets only, not deps), option `CKMPM_WARNINGS_AS_ERRORS` (ON in CI presets), `enable_testing()`, the three targets. `shaders/selftest.comp`: `layout(local_size_x=64)`, writes `out[i] = 2*i` for `i < count` (push constant `count`).
- [ ] **Step 5: `CMakePresets.json`** (version 6) — configure presets: `debug`, `release` (Ninja, `build/<preset>`), `ci` (inherits release, `CKMPM_USE_SYSTEM_DEPS=OFF`, `CKMPM_WARNINGS_AS_ERRORS=ON`), `vs2022` (Visual Studio 17 2022 generator, x64, for Windows IDE users). Matching build and test presets. Windows Ninja presets expect a VS Developer shell (document in README).
- [ ] **Step 6: `Makefile`** (thin wrapper; `PRESET ?= debug`): `configure`, `build` (default), `release`, `run` (`ARGS=` passthrough), `selftest`, `test`, `lsp` (symlink `build/$(PRESET)/compile_commands.json` → `./compile_commands.json`; also run after `configure`), `format` (clang-format over `src tests`), `package` (release + `cpack`), `clean`. `.clangd` points `CompilationDatabase: .`; `.clang-format` based on LLVM, 4-space indent, column 100.
- [ ] **Step 7: `src/app/main.cpp`** parses CLI with `parse_cli`; on error prints it and returns 2; otherwise prints `ckmpm 0.1.0` for now (selftest/viewer wired in Tasks 3–4).
- [ ] **Step 8: Verify**
  - Run: `make test` → all `test_cli` cases PASS.
  - Run: `make lsp && test -f compile_commands.json` → exists, lists `src/app/cli.cpp`.
  - Run: `cmake --preset ci && cmake --build --preset ci` on this Arch box → builds with fetched deps only and warnings-as-errors.
- [ ] **Step 9: Commit** — `build: cross-platform CMake, pinned deps, embedded shaders, Makefile`

### Task 3: Vulkan context, GPU timer, headless self-test

**Files:**
- Create: `src/gpu/context.hpp/.cpp`, `src/gpu/timer.hpp/.cpp`, `src/gpu/selftest.hpp/.cpp`, `tests/test_timer_math.cpp`
- Modify: `src/app/main.cpp`

**Interfaces:**
- Consumes: `Options` (Task 2), `ckmpm::shaders::selftest_comp`.
- Produces:
  - `struct GpuContextDesc { bool enable_validation; bool require_validation; bool headless; std::optional<std::string> adapter_substring; SDL_Window* window = nullptr; };`
  - `class GpuContext` — `static std::expected<std::unique_ptr<GpuContext>, std::string> create(const GpuContextDesc&);` accessors `instance()`, `physical_device()`, `device()`, `allocator()` (VmaAllocator), `queue()` / `queue_family()` (one graphics+compute queue with timestamp support), `surface()` (null when headless), `timestamp_period_ns()`, `device_name()`, `driver_info()`, `validation_error_count()`.
  - `class GpuTimer` — `GpuTimer(GpuContext&, uint32_t max_scopes);` `void reset(VkCommandBuffer);` `uint32_t begin(VkCommandBuffer, std::string_view name);` `void end(VkCommandBuffer, uint32_t scope);` `std::vector<TimedScope> resolve();` where `struct TimedScope { std::string name; double ms; };`
  - `double ckmpm::ticks_to_ms(uint64_t begin, uint64_t end, double period_ns, uint32_t valid_bits);` (pure, handles `valid_bits < 64` masking).
  - `int ckmpm::run_selftest(const Options&);` returns 0 on pass.
- [ ] **Step 1: Failing test** `tests/test_timer_math.cpp`: `ticks_to_ms(1000, 3000, 52.083332, 64) ≈ 0.104167` (±1e-6); `ticks_to_ms(0, 1'000'000, 1.0, 64) == 1.0`; with `valid_bits=36`, `ticks_to_ms(0xF'FFFF'FFF0, 0x10, 1.0, 36)` wraps to 32 ticks → `3.2e-5` ms.
- [ ] **Step 2: Run** `make test` → FAIL (undefined `ticks_to_ms`).
- [ ] **Step 3: Implement `GpuContext`** with vk-bootstrap (API 1.3, enable `synchronization2`, `dynamicRendering`, `hostQueryReset`; require `timestampComputeAndGraphics` or a queue with `timestampValidBits>0`; prefer discrete GPU unless `adapter_substring` matches device name case-insensitively), volk (`volkInitialize`, `volkLoadInstance`, `volkLoadDevice`), VMA with volk-imported functions. Debug messenger counts ERROR-severity messages and prints them; enable `VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT`. If layers unavailable: warn and continue, unless `require_validation` → error. Headless instance needs no surface extensions.
- [ ] **Step 4: Implement `GpuTimer` and `ticks_to_ms`**; `resolve()` uses `vkGetQueryPoolResults` with `VK_QUERY_RESULT_64_BIT | WAIT_BIT`.
- [ ] **Step 5: Implement `run_selftest`**: create headless context (validation on in Debug or when `--require-validation`), VMA buffer of 1,048,576 uint32, compute pipeline from embedded SPIR-V, dispatch inside a timer scope `"selftest_fill"`, synchronization2 barrier, copy to host-visible readback, verify `out[i]==2*i`, print `device`, `driver`, `selftest_fill ms`, `validation errors`. Exit 0 only if data correct **and** validation errors == 0. Any `create` error → print reason, return 3. Wire into `main.cpp`.
- [ ] **Step 6: Verify**
  - `make test` → timer math PASS.
  - `make selftest` on this machine → prints Iris Xe (or chosen) device, a positive ms value, `validation errors: 0`, exit 0.
  - Lavapipe: `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.x86_64.json build/debug/ckmpm --selftest --require-validation` → exit 0 (install `vulkan-swrast` / validation layers locally if missing).
  - No driver: `VK_DRIVER_FILES=/nonexistent build/debug/ckmpm --selftest; echo $?` → one-line reason, `3`.
  - No layers: `VK_LAYER_PATH=/nonexistent VK_ADD_LAYER_PATH= build/debug/ckmpm --selftest` → warning line, exit 0.
- [ ] **Step 7: Commit** — `feat(gpu): Vulkan context, timestamp timer and headless selftest`

### Task 4: Window, swapchain and ImGui viewer shell

**Files:**
- Create: `src/viewer/viewer.hpp/.cpp`, `src/viewer/swapchain.hpp/.cpp`, `src/viewer/imgui_layer.hpp/.cpp`
- Modify: `src/app/main.cpp`

**Interfaces:**
- Consumes: `GpuContext`, `GpuTimer`, `Options`.
- Produces: `int ckmpm::run_viewer(const Options&);` — later tasks add simulation/render passes inside the frame loop between `GpuTimer::begin/end` scopes.
- [ ] **Step 1: Implement** SDL3 window (1280×720, resizable, `SDL_WINDOW_VULKAN`), surface via `SDL_Vulkan_CreateSurface`, swapchain via `vkb::SwapchainBuilder` (FIFO default, toggle MAILBOX/IMMEDIATE in UI for unthrottled timing), 2 frames in flight, dynamic rendering clear pass, ImGui (SDL3 + Vulkan backends, dynamic rendering, own descriptor pool). ImGui panel shows: device name, driver, frame ms (CPU), GPU per-scope ms from `GpuTimer` (scopes `"clear"`, `"imgui"`), present mode selector. Recreate swapchain on resize/out-of-date; skip rendering while minimized or extent is 0.
- [ ] **Step 2: Verify manually** (`make run`): window opens, panel shows Iris/RTX name and nonzero GPU ms; resize, maximize, minimize-restore without validation errors (console shows none); close exits 0.
- [ ] **Step 3: Commit** — `feat(viewer): SDL3 window, swapchain, ImGui panel with GPU timings`

### Task 5: Release packaging (CPack)

**Files:**
- Create: `cmake/Packaging.cmake`
- Modify: `CMakeLists.txt`

- [ ] **Step 1: Implement** `install(TARGETS ckmpm RUNTIME DESTINATION bin)`, install `README.md`, `LICENSE` (if present; otherwise note in README), `docs/ai-use-log.md`, a `THIRD_PARTY_LICENSES.md` listing deps and licenses. CPack: `TGZ` on Linux, `ZIP` on Windows; `CPACK_PACKAGE_FILE_NAME` = `ckmpm-${PROJECT_VERSION}-linux-x86_64` / `-windows-x64`. Linux release adds `-static-libstdc++ -static-libgcc`.
- [ ] **Step 2: Verify**: `make package` → `build/release/ckmpm-0.1.0-linux-x86_64.tar.gz`; `cd /tmp && tar xf …/ckmpm-0.1.0-linux-x86_64.tar.gz && ./ckmpm-0.1.0-linux-x86_64/bin/ckmpm --selftest` → exit 0; `ldd` on the binary shows no `libstdc++`/`libSDL3`.
- [ ] **Step 3: Commit** — `build: CPack packaging for Linux tar.gz and Windows zip`

### Task 6: CI workflow

**Files:**
- Create: `.github/workflows/ci.yml`

- [ ] **Step 1: Write workflow** — triggers: push to `main`, pull requests. Matrix:
  - `ubuntu-24.04` + `g++-14`; `ubuntu-24.04` + `clang-18`; `windows-2022` + MSVC (`ilammy/msvc-dev-cmd` for Ninja).
  - Steps: checkout → install Ninja (+ on Linux: `glslang-tools mesa-vulkan-drivers vulkan-validationlayers libx11-dev libxext-dev libwayland-dev libxkbcommon-dev` and other SDL3 build deps) → cache `build/ci/_deps` keyed on `hashFiles('cmake/Dependencies.cmake')` → `cmake --preset ci` → `cmake --build --preset ci` → `ctest --preset ci --output-on-failure`.
  - Linux only: `VK_DRIVER_FILES=/usr/share/vulkan/icd.d/lvp_icd.x86_64.json build/ci/ckmpm --selftest --require-validation`.
  - Windows: no GPU on runners → selftest skipped; build + unit tests only (state this in README).
- [ ] **Step 2: Verify**: push branch, open PR; all three jobs green. If lavapipe lacks a needed feature, record it in `docs/methods/ci.md` and relax only that job's requirement, not the app.
- [ ] **Step 3: Commit** — `ci: build, test and lavapipe selftest on Linux and Windows`

### Task 7: Release workflow

**Files:**
- Create: `.github/workflows/release.yml`

- [ ] **Step 1: Write workflow** — trigger: tag `v*`. Jobs: `linux` on `ubuntu-22.04` (install `g++-14` from `ppa:ubuntu-toolchain-r/test`, glibc 2.35 baseline) and `windows` on `windows-2022`; each runs `cmake --preset ci`, build, ctest, `cpack --config build/ci/CPackConfig.cmake`, uploads the archive; final job creates the GitHub release with both assets (`softprops/action-gh-release`, pinned major) and checks the tag version equals `PROJECT_VERSION` (fail otherwise).
- [ ] **Step 2: Verify**: push tag `v0.1.0-rc1` on a branch build → release draft has `ckmpm-0.1.0-linux-x86_64.tar.gz` and `ckmpm-0.1.0-windows-x64.zip`; delete the rc release/tag after checking. (Version check: tag `v0.1.0-rc1` maps to `0.1.0`; document the rule.)
- [ ] **Step 3: Commit** — `ci: tagged release for Windows x64 zip and Linux tar.gz`

### Task 8: Pre-commit hooks (format + lint)

Added 2026-12-04 at the user's request. Decision: the Python `pre-commit` framework (not a raw git hook) — it pins tool versions per repo on Windows and Linux alike (clang-format drift between teammates is the main risk), and CI runs the identical config.

**Files:**
- Create: `.pre-commit-config.yaml`, `.clang-tidy`, `scripts/clang-tidy-staged.py`
- Modify: `Makefile` (targets `hooks`, `lint`), `.github/workflows/ci.yml` (lint job), `README.md` + `CLAUDE.md` (one-time setup line), and reformat existing sources once

- [ ] **Step 1: `.pre-commit-config.yaml`** — hooks, each pinned to an exact `rev` verified to exist:
  - `pre-commit/pre-commit-hooks`: `trailing-whitespace`, `end-of-file-fixer`, `check-yaml`, `check-added-large-files` (`--maxkb=1024`, excluding `docs/target/*.pdf`), `mixed-line-ending` (`--fix=lf`), `check-merge-conflict`.
  - `pre-commit/mirrors-clang-format` (pinned clang-format version) on `\.(cpp|hpp|h|comp|vert|frag|glsl)$`, using the repo `.clang-format`.
  - `rhysd/actionlint` on `.github/workflows/`.
  - local hook `clang-tidy-staged` (`language: python`, `additional_dependencies: [clang-tidy==<pinned>]`, files `\.(cpp|hpp)$`, exclude `build/|_deps/`) running `scripts/clang-tidy-staged.py`.
- [ ] **Step 2: `scripts/clang-tidy-staged.py`** — finds `compile_commands.json` (repo root symlink, else `build/debug/`); if absent prints `clang-tidy skipped: run 'make configure' first (CI still lints)` and exits 0; otherwise runs clang-tidy with `-p <dir> --quiet --warnings-as-errors=*` on the given files (headers checked via the including TU), exit code propagated. Pure stdlib, works on Windows.
- [ ] **Step 3: `.clang-tidy`** — `bugprone-*, performance-*, modernize-*, readability-*, cppcoreguidelines-*, misc-*` minus the noisy ones (`modernize-use-trailing-return-type, readability-identifier-length, readability-magic-numbers, cppcoreguidelines-avoid-magic-numbers, cppcoreguidelines-pro-type-reinterpret-cast, cppcoreguidelines-pro-bounds-pointer-arithmetic, cppcoreguidelines-pro-type-union-access, misc-include-cleaner`, plus any others needed for Vulkan C-API code, each listed with a one-line reason as a YAML comment); `HeaderFilterRegex` limited to `src/`; `WarningsAsErrors: '*'`.
- [ ] **Step 4: Makefile** — `hooks` (`pre-commit install`), `lint` (`pre-commit run --all-files`). Fix all existing findings so `make lint` passes on the whole tree.
- [ ] **Step 5: CI** — add a `lint` job (ubuntu-24.04): configure `debug` preset (for compile_commands), `pipx run pre-commit run --all-files --show-diff-on-failure`.
- [ ] **Step 6: Verify** — `make hooks`; stage a deliberately misformatted `.cpp` change → `git commit` is rejected and the file is reformatted; stage a change with a clang-tidy finding (e.g. `NULL` instead of `nullptr`) → rejected; clean change → commit succeeds; `make lint` exits 0. Revert test edits.
- [ ] **Step 7: Commit** — `build: pre-commit hooks for clang-format and clang-tidy`

### Task 9: Development flow, PR templates, CONTRIBUTING

Added 2026-12-04 at the user's request; PR template approved by the user (plus a "UI changes" section).

**Files:**
- Create: `CONTRIBUTING.md`, `.github/pull_request_template.md`, `.github/PULL_REQUEST_TEMPLATE/release.md`
- Modify: `CLAUDE.md` (3-line pointer to the flow), `README.md` (link to CONTRIBUTING)

- [ ] **Step 1: `CONTRIBUTING.md`** — flow: branch from `dev` as `feat/<topic>`, `fix/<topic>`, `exp/<topic>` (experiments/benchmarks), `docs/<topic>`; PR into `dev`, squash merge, CI + pre-commit green, no required approvals for now (user decision 2026-12-04; revisit when the team grows); `dev` → `main` only via a "Release vX.Y.Z" PR using the release template, merge commit (no squash); tag `vX.Y.Z` on `main` after merge triggers the release workflow (version must equal `PROJECT_VERSION`, pre-release suffix allowed). One-time setup (`pipx install pre-commit && make hooks`), commit message style (conventional: feat/fix/docs/build/ci/exp), the docs rule (target/methods/results, AI-use log), and a "Branch protection to configure on GitHub" checklist: `main` and `dev` protected, require PR, require status checks (CI jobs + lint), no force-push, `main` requires PR from `dev` only (by convention).
- [ ] **Step 2: `.github/pull_request_template.md`** — exactly the template approved in conversation: What & why; Type checkboxes (Feature, Fix, Experiment/benchmark, Docs, Build/CI); How it was tested (GPU | OS | Driver | Result table; `make test`; `ckmpm --selftest` with validation 0 errors; viewer run with no validation errors if rendering/sim touched); Numbers (before → after per pass per GPU, command, `docs/results/` link; no speedup claims without this); Correctness (CPU reference within tolerances at stated checkpoints; no NaN/inverted particles, mass error ≤ 1e-4); **UI changes** (new section: screenshots or a short GIF/video before → after, which panel/controls changed, tested at which window size; write "None" if no UI change); Docs (methods/results/ai-use-log checkboxes); Notes for reviewer.
- [ ] **Step 3: `.github/PULL_REQUEST_TEMPLATE/release.md`** — version bump in `CMakeLists.txt` matches the planned tag; changelog bullet list since last release; CI green on Windows + Linux; manual smoke test table (Iris Xe Linux, RTX 3050 Linux, RTX 3050 Windows: `--selftest`, viewer opens, no validation errors); docs/results up to date; after merge: tag `vX.Y.Z` on main.
- [ ] **Step 4: Verify** — markdown renders (no broken relative links: check every link target exists); `pre-commit run --all-files` passes on the new files.
- [ ] **Step 5: Commit** — `docs: contributing flow and PR templates`

---

## Out of scope for this plan

All MPM work (CPU reference, Q/CK kernels, P2G strategies, particle rendering, experiments) — planned next from the spec once this skeleton is in place.
