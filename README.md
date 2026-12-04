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
- A C++23 compiler (GCC/Clang on Linux, MSVC from VS 2022 on Windows)
- GPU driver with Vulkan 1.3
- Optional, for dev validation layers: Vulkan SDK (Windows) or the
  `vulkan-validation-layers` package (Arch Linux)

## Build
Linux (with make):

```sh
make build            # debug build in build/debug
make release          # optimized build in build/release
```

Windows, from a VS 2022 Developer shell (no make needed):

```bat
cmake --preset release
cmake --build --preset release
```

You can also open the folder in Visual Studio with the `vs2022` preset.
CMake presets: `debug`, `release`, `ci`, `vs2022`.

## Run
```sh
make run ARGS="..."   # build and run ckmpm, ARGS passed through
make selftest         # ckmpm --selftest: headless GPU check
make test             # run tests
```

Executable is `ckmpm` (under `build/<preset>`). Run `make` targets with
`PRESET=release` to use another preset. Tagged releases ship
`ckmpm-<version>-windows-x64.zip` and `ckmpm-<version>-linux-x86_64.tar.gz`.

## Documentation
Project rules and docs layout are in [CLAUDE.md](CLAUDE.md): `docs/target/` is
what we aim for, `docs/methods/` is how we implemented it, `docs/results/` is
what we measured. AI use is logged in [docs/ai-use-log.md](docs/ai-use-log.md).

## License
Not yet chosen.
