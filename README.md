# CK-MPM vs quadratic MPM on laptop GPUs

Term project for 2110479 Computer Graphics. A 3D MLS-MPM simulator and viewer in
C++23 / Vulkan compute that reproduces, in reduced form, the core claim of
CK-MPM (Liu, Wang, Li, ACM TOG 44(4), 2025): a compact C²-continuous kernel on
two staggered grids is faster and less diffusive than quadratic B-spline MPM. We
measure the runtime saving and accuracy trade-off on Intel Iris Xe and RTX 3050
Laptop GPUs, on Windows and Linux.

## Requirements
- CMake >= 3.25
- Ninja, or Visual Studio 2022 (Windows)
- A C++23 compiler: GCC >= 14 or Clang >= 18 (Linux), MSVC >= 19.40 from
  VS 2022 17.10 or newer (Windows)
- C++ standard library: libstdc++ >= 14 or libc++ >= 18 (Linux). Clang against
  an older libstdc++ (for example Ubuntu 22.04's libstdc++ 12) does not work
- Optional: `glslc` or `glslangValidator` on PATH (otherwise glslang is built
  from source during the build)
- GPU driver with Vulkan 1.3
- Optional, for dev validation layers: Vulkan SDK (Windows) or the
  `vulkan-validation-layers` package (Arch Linux)

## Build
Linux (with make):

```sh
make build            # debug build in build/debug (configures first if needed)
make release          # optimized build in build/release
```

Windows, from a VS 2022 Developer shell (the Ninja presets need `cl` on PATH;
no make needed):

```bat
cmake --preset release && cmake --build --preset release
```

You can also open the folder in Visual Studio with the `vs2022` preset.
CMake presets: `debug`, `release`, `ci`, `vs2022`. Dependencies are fetched and
pinned by CMake; the `debug` preset uses installed packages when found, while
`release` and `ci` always use the fetched pinned versions (`ci` also treats
warnings as errors).

## Git hooks (format + lint)
One-time setup per clone, on Windows and Linux alike (needs Python):

```sh
pipx install pre-commit   # or: pip install --user pre-commit
make hooks                # or: pre-commit install
```

Each commit then runs the hooks in `.pre-commit-config.yaml` on the staged
files: clang-format and clang-tidy at pinned versions, actionlint, and
whitespace/YAML checks. clang-tidy needs `compile_commands.json` (`make
configure`, or any Ninja preset) and is skipped without it. `make lint` (or
`pre-commit run --all-files`) checks the whole tree. CI runs the same hooks on
every push and pull request, so a skipped local check still fails there.

## Run
```sh
make run ARGS="..."   # build and run ckmpm, ARGS passed through
make selftest         # ckmpm --selftest: headless GPU check
make test             # run tests
```

Executable is `ckmpm`: `build/<preset>/ckmpm` for the Ninja presets
(`debug`, `release`, `ci`), `build\vs2022\<Debug|Release>\ckmpm.exe` for
`vs2022`. Run `make` targets with
`PRESET=release` to use another preset. Tagged releases ship
`ckmpm-<version>-windows-x64.zip` and `ckmpm-<version>-linux-x86_64.tar.gz`.

`make package` builds the release preset from fetched dependencies and runs
CPack, writing `build/release/ckmpm-<version>-linux-x86_64.tar.gz`. On Windows,
after the Ninja `release` preset build above, `cpack` in `build\release` writes
`ckmpm-<version>-windows-x64.zip`; with the `vs2022` preset (multi-config) run
`cpack -C Release` in `build\vs2022` after building the Release configuration.
The archive holds `bin/ckmpm[.exe]`, this README, `THIRD_PARTY_LICENSES.md` and
`docs/ai-use-log.md`.

## Releases
Pushing a tag `vX.Y.Z` (on `main`) publishes both archives as a GitHub release
(`.github/workflows/release.yml`). The tag minus the leading `v` and any
`-suffix` must equal the project `VERSION` in `CMakeLists.txt`, or the workflow
fails; `v0.1.0-rc1` is accepted for 0.1.0 and creates a pre-release. Details:
[docs/methods/release.md](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/release.md).

## Continuous integration
GitHub Actions (`.github/workflows/ci.yml`) builds the `ci` preset and runs the
unit tests on Linux (GCC 14, Clang 18) and Windows (MSVC), for every push to
`main` and `dev` and every pull request. On Linux it also runs
`ckmpm --selftest --require-validation` on the lavapipe software Vulkan driver.
Windows CI builds and runs the unit tests but cannot run the GPU selftest,
because the runners have no GPU. A separate `lint` job runs every pre-commit
hook on the whole tree. See
[docs/methods/ci.md](https://github.com/ilcubo/cg-proj/blob/main/docs/methods/ci.md).

## Contributing
Branch flow, pull requests, commit style and releases:
[CONTRIBUTING.md](https://github.com/ilcubo/cg-proj/blob/main/CONTRIBUTING.md).

## Documentation
The project rules (`CLAUDE.md`) and the docs live in the repository,
<https://github.com/ilcubo/cg-proj>, and are not part of the release archive:
`docs/target/` is what we aim for, `docs/methods/` is how we implemented it,
`docs/results/` is what we measured. AI use is logged in `docs/ai-use-log.md`,
which the archive does include.

## License
Not yet chosen.
