# Release

Workflow: `.github/workflows/release.yml`. Branch flow is feature -> `dev` ->
`main`; release tags are created on `main`. Pushing a tag `v*` builds both
binary archives and the technical report PDF, then publishes a GitHub release:

- `ckmpm-<version>-linux-x86_64.tar.gz`
- `ckmpm-<version>-windows-x64.zip`
- `ckmpm-<version>-report.pdf`

## Tag and version rule
The tag must be `vX.Y.Z` or `vX.Y.Z-<suffix>` (for example `v0.1.0`,
`v0.1.0-rc1`). The `v` and any `-suffix` are stripped and the rest must equal the
`VERSION` in `project(ckmpm VERSION ...)` in `CMakeLists.txt`, otherwise the
first job fails before anything is built (`v0.2.0` against 0.1.0 fails). A
suffix makes the GitHub release a pre-release. The archive names come from
`PROJECT_VERSION`, so `v0.1.0-rc1` produces `ckmpm-0.1.0-*` assets. To release,
bump `VERSION` in `CMakeLists.txt`, merge to `main`, then tag that commit.

## Jobs
1. `check`: the tag/version rule above; outputs the version and the pre-release flag.
2. `linux` on `ubuntu-22.04` (glibc 2.35 baseline) with `g++-14` from
   `ppa:ubuntu-toolchain-r/test`. Same dependencies as CI. `libdecor-0-dev`,
   `libxss-dev`, `libxtst-dev` and `vulkan-tools` are installed one by one and
   only warn when missing, since SDL3 builds without the matching feature.
   Then `cmake --preset ci`, build, `ctest`, and
   `cpack --config build/ci/CPackConfig.cmake -B dist`.
3. `windows` on `windows-2022`: the same steps with MSVC. The `ci` preset is Ninja
   single-config, so `cpack` needs no `-C Release`. The job extracts the zip and
   checks `bin/ckmpm.exe` does not import the dynamic VC runtime (static `/MT`).
4. `report` on `ubuntu-24.04`: installs TeX Live (`acmart`, Libertine/Inconsolata/NewTX
   fonts, BibTeX) and `poppler-utils`, builds `deliverables/report/main.pdf` via
   `make -C deliverables/report`, checks for undefined references/citations, 4--6
   pages (`pdfinfo`), and embedded Libertine/Inconsolata fonts (`pdffonts`), then
   stages `dist/ckmpm-<version>-report.pdf` as `package-report`.
5. `release`: the only job with `contents: write`. Downloads all `package-*`
   artifacts and creates the release with `softprops/action-gh-release@v2`.

## Linux package checks
Run against the archive extracted into a fresh directory, not the build tree:
- `readelf -d bin/ckmpm` may list only `libc.so.6`, `libm.so.6`,
  `ld-linux-x86-64.so.2` as NEEDED; no `GLIBCXX`/`CXXABI`/`GCC_` symbol versions
  (libstdc++ and libgcc are static).
- The highest `GLIBC_x.y` symbol version printed by `objdump -T` must be <= 2.35.
- `bin/ckmpm --selftest --require-validation` on lavapipe, strictly. The only
  tolerated failure is exit code 3 together with the message
  `VK_LAYER_KHRONOS_validation is not available` (the validation layer cannot be
  loaded on jammy). Then the job warns and runs a plain `--selftest`, which still
  proves the glibc 2.35 package starts and computes correctly but runs without
  validation (a Release build). Any exit 1 (validation errors or wrong values) or
  exit 3 for another reason fails the job. The log prints which path was taken
  (`selftest path: strict ...` or `selftest path: plain ...`); a warning means
  validation did not run on jammy for this release. CI on ubuntu-24.04 enforces
  validation on the same code.

jammy's `glslang-tools` is old (11.x). The job probes the exact command line
that `cmake/Shaders.cmake` uses (`-V --target-env vulkan1.3 --depfile`) and, if
it fails, configures with `-DCKMPM_FETCH_GLSLANG=ON` to build glslang from source.

## What was verified without GitHub
Not run on a real runner (tags are never pushed from the dev machine). Checked
locally: YAML parse, `actionlint`, the version-check script for `v0.1.0` (pass),
`v0.1.0-rc1` (pass, pre-release), `v0.2.0` (fail), the NEEDED/GLIBC script and
selftest against a locally built package, and `make -C deliverables/report`
plus the `pdfinfo`/`pdffonts`/log checks (5 pages, Libertine + Inconsolata
embedded, zero undefined refs/citations). The local build host has glibc
2.43, so the GLIBC check correctly reports the locally built binary as too new;
only a jammy build can pass it. Unverified until a tag run: availability of
`g++-14` and the optional packages on jammy, the jammy validation-layer
fallback, the Windows `dumpbin` check, and the `ubuntu-24.04` TeX Live apt
package list. Use a `vX.Y.Z-rc1` tag to try it, then delete that release and tag.
