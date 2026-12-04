<!-- Title: "Release vX.Y.Z". Base: main, head: dev. Merge with a merge commit (no squash). -->

## Release vX.Y.Z

## Version
- [ ] `VERSION` in `CMakeLists.txt` equals the planned tag (without `v` and any `-suffix`)

## Changelog
<!-- Bullet list of what changed since the last release. -->
-

## CI
- [ ] CI green on Linux / GCC 14, Linux / Clang 19, Windows / MSVC
- [ ] Lint (pre-commit) green

## Manual smoke test
Run the release build from this branch on real hardware.

| Machine | `--selftest` | Viewer opens | No validation errors |
|---|---|---|---|
| Iris Xe, Linux | [ ] | [ ] | [ ] |
| RTX 3050 Laptop, Linux | [ ] | [ ] | [ ] |
| RTX 3050 Laptop, Windows | [ ] | [ ] | [ ] |

## Docs
- [ ] `docs/results/` is up to date with the measurements behind this release
- [ ] `docs/methods/` matches what was implemented
- [ ] `docs/ai-use-log.md` is up to date

## After merge
- [ ] Tag `vX.Y.Z` on the `main` merge commit and push the tag (use `vX.Y.Z-<suffix>` for a pre-release)
- [ ] The release workflow published both archives (`ckmpm-<version>-windows-x64.zip`, `ckmpm-<version>-linux-x86_64.tar.gz`)
- [ ] Back-merge `main` into `dev` (PR `main` -> `dev`, **Create a merge commit**, not squash)
