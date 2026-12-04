## What & why
<!-- One or two sentences. Link the spec/plan section or the issue. -->

## Type
- [ ] Feature
- [ ] Fix
- [ ] Experiment / benchmark
- [ ] Docs
- [ ] Build / CI

## How it was tested
| GPU | OS | Driver | Result |
|---|---|---|---|
|  |  |  |  |

- [ ] `make test` passes (Windows: `ctest --preset debug`)
- [ ] `ckmpm --selftest` passes with validation (0 errors) (`make selftest`; Windows: `build\debug\ckmpm.exe --selftest`)
- [ ] Viewer run, no validation errors (if rendering or simulation was touched)

## Numbers (if this changes performance or accuracy)
<!--
Before -> after, per pass, per GPU.
The command used, and a link to the docs/results/ entry.
No speedup claims without this.
-->

## Correctness (if simulation code changed)
- [ ] CPU reference comparison within tolerances (state which checkpoints):
- [ ] No NaN or inverted particles, mass error <= 1e-4

## UI changes
<!--
Screenshots or a short GIF/video, before -> after.
Which panel/controls changed, and the window size tested.
Write "None" if there is no UI change.
-->

## Docs
- [ ] `docs/methods/` updated if the approach changed or deviates from `docs/target/`
- [ ] `docs/results/` entry for new measurements
- [ ] `docs/ai-use-log.md` updated if AI helped

## Notes for reviewer
<!-- Risky spots, open questions. -->
