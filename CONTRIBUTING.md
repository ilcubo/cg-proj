# Contributing

Short version: branch from `dev`, open a PR into `dev`, keep CI and the hooks
green, squash merge. `main` only moves through release PRs.

## One-time setup
Build prerequisites per platform: [README](README.md#getting-started).

Linux:
```sh
pipx install pre-commit   # or: pip install --user pre-commit
make hooks                # or: pre-commit install
make configure            # writes compile_commands.json, which clang-tidy needs
```

Windows, from a VS 2022 Developer shell (x64), no make needed:
```bat
pip install --user pre-commit
pre-commit install
cmake --preset debug
```
The `debug` preset writes `build\debug\compile_commands.json`; the hook finds it
there (see [README](README.md#editor-setup-clangd) for clangd).

Every commit then runs clang-format, clang-tidy, actionlint and whitespace
checks (see [README](README.md#git-hooks)). Fix findings; do not use
`--no-verify`, because CI's `Lint (pre-commit)` job runs the same hooks on the
whole tree. `make lint` (Windows: `pre-commit run --all-files`) checks
everything locally.

Before opening a PR, build and test:

| Linux | Windows (VS 2022 Developer shell) |
|---|---|
| `make build` | `cmake --preset debug` then `cmake --build --preset debug` |
| `make test` | `ctest --preset debug` |
| `make selftest` | `build\debug\ckmpm.exe --selftest` |

## Branches
| Branch | Use |
|---|---|
| `main` | Released state. Only changed by release PRs from `dev`. |
| `dev` | Integration branch. Every change lands here through a PR. |
| `feat/<topic>` | New functionality. |
| `fix/<topic>` | Bug fixes. |
| `exp/<topic>` | Experiments and benchmarks. |
| `docs/<topic>` | Documentation only. |

Branch from `dev`. Keep branches short-lived and rebase or merge `dev` into
them before the PR if they fall behind.

## Pull requests into `dev`
1. Push your branch and open a PR with base `dev`. The default template
   (`.github/pull_request_template.md`) opens automatically; fill in every
   section or write "None" / "n/a".
2. Required: the CI jobs and `Lint (pre-commit)` pass.
3. Approvals are not required for now (team decision, 2026-12-04). Revisit
   this when the team grows. Ask for a review anyway when the change touches
   simulation code or the Vulkan synchronization.
4. Merge with **squash** (merge commits are only for the back-merge after a
   release). The PR title becomes the commit message, so it follows the commit
   style below.

## Commit and PR title style
Conventional prefix, imperative summary, no trailing period:
`feat`, `fix`, `docs`, `build`, `ci`, `style`, `refactor`, `exp`, `test`.
Examples: `feat(viewer): particle point rendering`, `exp: P2G strategy
benchmark on Iris Xe`, `fix(gpu): wait on the right timeline value`.

## Docs rule
Details are in [CLAUDE.md](CLAUDE.md#docs-rule-important).
- [`docs/target/`](docs/target) is the goal. Change it only when the goal changes.
- [`docs/methods/`](docs/methods) is how we actually did it. Update it when the
  approach changes or deviates from the target.
- [`docs/results/`](docs/results) holds every measurement (date, commit, GPU,
  OS, driver, command, raw data). No performance or accuracy claim without an
  entry here.
- [`docs/ai-use-log.md`](docs/ai-use-log.md): log all AI help, with the human
  check or correction.

## Releases
1. Bump `VERSION` in `CMakeLists.txt` on a branch into `dev`.
2. Open a PR from `dev` into `main` titled `Release vX.Y.Z`, using the release
   template: on GitHub append `?template=release.md` to the compare URL, or run
   `gh pr create --base main --head dev --template release.md`.
3. Merge with a **merge commit** (no squash), so `dev` and `main` keep a shared
   history.
4. Tag `vX.Y.Z` on `main` after the merge and push the tag. The release
   workflow publishes both archives. The tag, after stripping `v` and any
   `-suffix`, must equal `PROJECT_VERSION`; a suffix (for example `v0.1.0-rc1`)
   makes it a pre-release.
5. After each release, back-merge `main` into `dev`: open a PR `main` -> `dev`
   and merge it with **Create a merge commit** (not squash). This puts the
   release merge commit into `dev`'s history, so the next `dev` -> `main` PR
   starts from a shared base. (Locally, only if protection allows it:
   `git switch dev && git merge --no-ff main && git push`; prefer the PR.)

Details and the checks the workflow runs: [docs/methods/release.md](docs/methods/release.md).
CI jobs: [docs/methods/ci.md](docs/methods/ci.md).

## Branch protection to configure on GitHub
Repository owner, once (Settings -> Branches). The `dev` branch must exist first
(`git push origin main:dev`, or create it in the GitHub UI).

- [ ] Repository default branch: `dev` (Settings -> General). This is also the
      branch clones check out and the one GitHub reads PR templates from, so
      `.github/` must be on `dev` first
- [ ] `main` and `dev`: require a pull request before merging
- [ ] `main` and `dev`: require status checks to pass: `Linux / GCC 14`,
      `Linux / Clang 18`, `Windows / MSVC`, `Lint (pre-commit)`. Do not require
      branches to be up to date (the back-merge step above covers `main`)
- [ ] `main` and `dev`: block force pushes and deletion
- [ ] Required approvals: 0 for now (see above)
- [ ] Merge methods (repo-wide, not per branch): allow squash merging and merge
      commits, disallow rebase merging. Squash for feature PRs into `dev`;
      merge commits only for release PRs and the back-merge (convention)
- [ ] Default commit message for squash merges: Pull request title
- [ ] `main` takes PRs from `dev` only (by convention; GitHub cannot restrict
      the source branch)
- [ ] Do not restrict tag creation until the first release has been tried with a
      `-rc` tag
