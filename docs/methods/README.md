# docs/methods — how we actually implemented it

Equations as implemented, design decisions, and every deviation from
`docs/target/` with the reason. If code and target disagree, the reason is
written here.

## Simulation

| File | Topic |
|---|---|
| [mpm-equations.md](mpm-equations.md) | The equations both kernels implement (Q and CK), material, walls, time step; deviations from the paper and the authors' code |
| [sim-base.md](sim-base.md) | Buffer layout, pass order, timers; how to add a pass, buffer or scene |
| [gpu-memory.md](gpu-memory.md) | VMA buffer placement; why the grid buffer has its own allocation on NVIDIA |
| [p2g-strategies.md](p2g-strategies.md) | G-link, G-coop, G-cser, S-atom; memory; G-coop width ablation and default (CK 16, Q 32); the init-time selector (`--strategy select`) |
| [scenes.md](scenes.md) | The procedural scenes and their parameters |

## Checking it

| File | Topic |
|---|---|
| [cpu-reference.md](cpu-reference.md) | The double-precision CPU reference, energy metrics, `.ckps` snapshot tools |
| [accuracy.md](accuracy.md) | GPU-vs-CPU checks, cantilever beam-theory comparison, energy tracing (`--trace`) |
| [gpu-validation.md](gpu-validation.md) | Validation layers, `--require-validation`, lavapipe, limits of sync validation, debug labels and RenderDoc captures |

## Rendering, build and release

| File | Topic |
|---|---|
| [rendering.md](rendering.md) | UNORM swapchain and colour encoding; headless recording (`--run --record`) |
| [viewer-ui.md](viewer-ui.md) | The viewer's demo panel: rebuild vs live settings, playback, stats, Q vs CK table, presentation mode, keys, `--exercise-ui` |
| [ci.md](ci.md) | CI jobs, what they check and cannot check, cache design |
| [release.md](release.md) | Release workflow, tag rule, package checks |

Images used by these files are in [`img/`](img/).
