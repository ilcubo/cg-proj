# AI-use log

Every use of AI help (research, code, testing, writing) is logged here with the
human check or correction. Every member must be able to explain submitted code.

| Date | Who | Tool | Used for | Human check / correction |
|---|---|---|---|---|
| 2026-12-04 | Jeerabhat (repo owner) | Claude Code (Claude Opus 5.5) | Project re-scoping (CK-MPM anchor), design spec, init plan, project scaffolding | Reviewed and approved design/plan |
| 2026-12-04 | Jeerabhat (repo owner) | Antigravity (Claude Sonnet 5.5) | Opened the project-skeleton PR, switched clang-format to Google style and reformatted, diagnosed the Clang 18 CI failure (std::expected) and moved CI to Clang 19, checked CONTRIBUTING compliance | Reviewed CI results (all four jobs green); build and tests re-run locally after the reformat |
| 2026-12-04 | Jeerabhat (repo owner) | Claude Code (Claude Opus 5.5, with one Claude Sonnet 5.5 subagent for Tasks 2-4) | Team task split; simulation-base plan; read the authors' CK-MPM code (commit 548f766) and wrote `docs/methods/mpm-equations.md`; shared C++/GLSL layout, GPU helpers, particle state/scenes/snapshots/error metrics, GPU simulator with placeholder passes, `--run` CLI, particles in the viewer, `docs/methods/sim-base.md` | Plan reviewed and approved by the owner before execution; K1 identities and CK D_p conditioning re-checked numerically; selftest/`--run --check`/viewer runs with 0 validation errors on Iris Xe; final whole-branch review by a fresh reviewer; equations still to be reviewed by lane B against the paper |
| 2026-12-05 | Jeerabhat (repo owner) | Claude Code (Claude Opus 5.5) | Follow-ups to the simulation base: CLI rejects ignored options and adds `--no-pass-timers`, snapshot format v2 with the run configuration, dispatch-limit check, upload barrier covers the vertex stage, `PointRenderer` cleanup on failure; viewer screenshots for the base PR | Tests written first and seen failing for the CLI, snapshot and dispatch checks; the barrier fix has no failing test (sync validation does not flag it) and rests on the spec; tests, selftest, `--run --check` q/ck and viewer with 0 validation errors on Iris Xe; still to be reviewed by the owner |
