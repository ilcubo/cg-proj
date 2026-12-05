# docs/methods — how we actually implemented it

Equations as implemented, design decisions, and every deviation from
`docs/target/` with the reason. If code and target disagree, the reason is
written here.

| File | Topic |
|---|---|
| [ci.md](ci.md) | CI jobs, what they check and cannot check, cache design |
| [release.md](release.md) | Release workflow, tag rule, package checks |
| [gpu-validation.md](gpu-validation.md) | Validation layers, `--require-validation`, lavapipe, limits of sync validation |
| [rendering.md](rendering.md) | UNORM swapchain and colour encoding; rule for linear rendering |
| [accuracy.md](accuracy.md) | GPU-vs-CPU checks, cantilever beam-theory comparison, energy tracing (`--trace`) |
