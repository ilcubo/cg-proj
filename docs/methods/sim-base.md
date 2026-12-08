# Simulation base: layout, passes and how to extend them

The shared base every lane builds on (plan:
`docs/target/plans/2026-12-04-sim-base.md`). Equations: `mpm-equations.md`.
Read this before adding a pass, a buffer or a scene.

## Current state

All five GPU MPM passes are implemented for **both** kernels (`q` and `ck`)
using the portable baseline P2G strategy **G-link** (`Strategy::GLink`):

| Pass | Now | Notes |
|---|---|---|
| `clear_grid` | real: zeroes `grid[]` and sets `bin_head[] = kEmptyBin` | per grid (`nodes_per_grid` threads) |
| `material` | real: neo-Hookean τ, `A_p` (equations §6.2–6.3), G-link linked-list bin insertion | `num_particles` threads |
| `p2g` | real: G-link serial gather over neighboring cell bins (Q: 27 cells, CK: 8 cells/grid) | per grid (`nodes_per_grid` threads) |
| `grid_update` | real: normalize by `m_i`, gravity·dt, slip walls at `wall_lo/wall_hi`, `pin` plane | per grid (`nodes_per_grid` threads) |
| `g2p` | real: APIC `v`, `C` (Q: `4·inv_dx·B_norm`, CK: `inv_dx·B_norm·D_norm⁻¹`), `F ← (I + dt·C)F`, advect + safety clamp | `num_particles` threads |

`placeholder_physics(Kernel)` (`src/sim/sim_params.hpp`) is `false` for both
`Kernel::Quadratic` and `Kernel::Compact`. All four P2G strategies (`GLink`,
`GCoop`, `GCser`, `SAtom`) are implemented; their extra passes and buffers are
in `p2g-strategies.md`.

`src/sim/cpu_stub.*` has been removed. Both `--check` / `--check-every <n>`
(`src/app/run_sim.cpp`) and `selftest` (`src/gpu/selftest.cpp`) now validate
the GPU against the double-precision MPM reference (`CpuReference` in
`src/sim/cpu_reference.{hpp,cpp}`; Python `.ckps` tools in
`scripts/{ckps,compare_snapshots}.py`; see `cpu-reference.md`). `selftest`
runs `free_fall[q|ck]` and `reference_drop[q|ck]` (400-step contact drop on a
15³ block) against `CpuReference` within spec §8 tolerances, plus rest, mass
conservation, 2000-step drop (with zero safety clamps), pinned block, and NaN
safety-clamp checks for both kernels.

## Who owns what

| Lane | Owns | Starts from |
|---|---|---|
| A — GPU core, performance | `src/gpu/`, `src/app/run_sim.cpp` (batching, `--bench`), S-atom | `ckmpm --run --bench out.json` |
| B — MPM maths | `shaders/{material,p2g,grid_update,g2p}.comp`, new strategy shaders, `src/sim/gpu_simulator.*` | `mpm-equations.md` |
| C — CPU reference, validation | `src/sim/cpu_stub.*` → CPU reference, `src/sim/metrics.*`, `scripts/` | `ckmpm --run --check`, `.ckps` snapshots |
| D — viewer, scenes | `src/viewer/`, `shaders/points.*`, `src/sim/scene.*` | `ckmpm` (viewer) |

`shaders/shared/sim_shared.h` and `src/sim/sim_params.*` are shared: change
them in their own small PR and tell the others.

## Data layout

One header, `shaders/shared/sim_shared.h`, is included by C++ (namespace
`ckmpm::gpu`) and GLSL (`#extension GL_GOOGLE_include_directive : require`,
`#include "shared/sim_shared.h"`). The uniform block's field list is written
once (`CKMPM_SIM_UNIFORM_FIELDS`) and expanded in both languages.

Descriptor set 0, shared by every simulation pass:

| Binding | GLSL name | Contents |
|---|---|---|
| `kBindUniforms` = 0 | `sim` (UBO, std140) | `SimUniforms`: `gravity_dt`, `h` (dx, inv_dx, m_p, V_p0), `material` (μ, λ, ρ), `grid_dims` (nodes per axis, `.w` nodes per grid), `counts` (particles, grids, kernel, strategy), `grid_offset[2]`, `wall_lo`, `wall_hi`, `pin` (x plane, y 1.0 enabled / 0.0 disabled) |
| `kBindX` = 1 | `px[]` | vec4 per particle, xyz position (m) |
| `kBindV` = 2 | `pv[]` | vec4 per particle, xyz velocity |
| `kBindF` = 3 | `pF[]` | 3 vec4 columns per particle: column c at `3·p + c` |
| `kBindC` = 4 | `pC[]` | as F |
| `kBindGrid` = 5 | `grid[]` | vec4 per node: xyz momentum (velocity after `grid_update`), w mass; `num_grids · nodes_per_grid` entries |
| `kBindAffine` = 6 | `pA[]` | 3 vec4 columns per particle: precomputed affine momentum matrix `A_p` |
| `kBindBinHead` = 7 | `bin_head[]` | `uint` per node (`num_grids · nodes_per_grid` entries); `kEmptyBin = 0xFFFFFFFF` when empty |
| `kBindBinNext` = 8 | `bin_next[]` | `uint` per particle per grid (`num_grids · num_particles` entries) for G-link linked lists |
| `kBindCounters` = 9 | `counters[]` | 4 `uint`s: `[0]` invalid `det F ≤ 0` count, `[1]` safety-clamp count (reset on `upload()`) |

Push constants (`push`): `grid` (which grid this dispatch works on, CK: 0 or
1) and `substep` (index within the recorded batch).

Grid indexing (GLSL helpers `clamp_base_node(base, stencil)` and
`node_index(g, node)` in `sim_shared.h`; use them in every grid pass, they
keep out-of-domain or NaN particles in bounds): nodes per axis `n + 1` for `n` cells; node `(i, j, k)` of grid
`g` is at index `g·nodes_per_grid + (k·ny + j)·nx + i` and at position
`(ijk + grid_offset[g])·dx`. Q: one grid, offset 0. CK: grid 0 at +1/4, grid
1 at −1/4 (`make_uniforms`). Walls: `3·dx` and `L − 3·dx` on every axis.

All particles have the same mass and volume (`h.z`, `h.w`), so there are no
per-particle mass buffers.

## Pass order and timer scopes

`GpuSimulator::record(cmd, timer, substeps)` records, per substep:

```
clear_grid (per grid) → material → p2g (per grid) → grid_update (per grid) → g2p
```

with a compute→compute barrier before every pass (the first one also covers
the previous submission). `clear_grid`, `p2g` (G-link gather), and `grid_update`
dispatch `nodes_per_grid` threads per grid; `material` and `g2p` dispatch
`num_particles` threads. Each pass is in a timer scope with exactly that
name; CK passes that run once per grid get two scopes with the same name.
`kMaxScopesPerSubstep = 8`. `record` never resets the timer and never touches
the step counter: callers call `advance_counters(n)` after the submission.

### Fused grid dispatch (`--fuse-grids`, off by default)

The two dispatches of a CK per-grid pass work on disjoint halves of the grid
buffers, yet the barrier before every pass also orders grid 1 after grid 0. A
RenderDoc capture showed this as 3 of CK's 8 barriers per substep with G-link
(`docs/results/2026-12-07-renderdoc-iris-xe/`). With
`SimParams::fuse_grids` (`--run --fuse-grids`), `clear_grid`, `p2g` (G-link,
G-cser and G-coop) and `grid_update` are each one dispatch over every grid:
the shaders take the grid as `push.grid + gl_WorkGroupID.y` (G-coop, which
already uses a 3D dispatch with one workgroup per node, stacks the grids along
z: `z = g * dims.z + k`), and the recorder dispatches `num_grids` groups in y
with `push.grid = 0`. Without the flag the recorder dispatches once per grid
with `y = 1`, so the shaders behave as before. Each fused pass has one timer
scope instead of two. Q has one grid and records the same commands either way.

Not fused:
- The G-coop scan (`bins_scan_block`, `bins_scan_add`): its upper levels
  (`bin_scan_l1`, `bin_scan_l2`) are one scratch buffer shared by the grids, so
  the per-grid scans must stay ordered.
- S-atom's `p2g` already scatters into both grids in one particle dispatch.

Why not just drop the barrier between the two dispatches: synchronization
validation treats a dispatch as touching the whole bound buffer, so two writes
to the same buffer without a barrier would be reported as a hazard even though
the ranges do not overlap. One dispatch has no such hazard; the debug selftest
and runs with `--require-validation` report 0 errors.

Checks (Iris Xe, debug build): the selftest's `fused_grids` checks compare
fused and per-grid CK runs on `block` for G-link, G-coop 16 and G-cser (and
S-atom where supported). After 1 step they are identical; after 200 steps they
differ by as much as two per-grid runs differ from each other (position RMSE
about 4e-8 of the domain), since the atomic bin fill changes the summation
order between runs anyway. `--run --check-every 100 --fuse-grids` passes
against `CpuReference` for `jelly` at 32^3 (G-link, G-coop, `select`). A
headless RenderDoc capture of CK `clustered` at 64^3 with G-link shows 80
dispatches and 80 barriers per 16 substeps instead of 128 and 128, with the
fused passes dispatched as `(4292, 2, 1)`.

Measured on Iris Xe in
[`docs/results/2026-12-08-fused-grids-iris-xe/`](../results/2026-12-08-fused-grids-iris-xe/):
CK G-link 27.7 % faster on `clustered` 32^3, 13.8 % on `block` 32^3, 9.1 % on
`clustered` 64^3, no measurable change on `uniform` 64^3, at 128^3 or with
G-coop; the time saved is in `p2g`, not in the barriers themselves.
`scripts/bench/fused_pairs.py` prints the paired tables.

Benchmark it with `scripts/bench/run_bench.py --strategies glink glink+fused
gcoop16 gcoop16+fused ...`: the `+fused` label adds `--fuse-grids`, and pairing
it with the plain label in the same randomized blocks gives the before/after.
Q runs make a control (same commands, so no difference is expected).

Callers:
- `--run` (`src/app/run_sim.cpp`): one command buffer of 16 substeps,
  recorded once and resubmitted, plus one remainder buffer; an extra `batch`
  scope around each buffer gives the completed GPU ms per substep.
- Viewer: 1–32 substeps per frame (panel slider, default 8), then
  compute→vertex, then the points. Material and time-step changes from the
  panel go through `set_live_params` (uniforms only; `viewer-ui.md`).
- Selftest: per-kernel free-fall and 400-step contact checks against
  `CpuReference` (15³ block), plus rest, mass, 2000-step drop, pin, and NaN
  safety-clamp checks.

## How to

**Replace a placeholder pass (lane B).** Edit the shader; keep its name,
local size (`kWorkgroupSize`) and push constants. Run
`ckmpm --run --check` (will fail against the stub once physics is real: switch
the check to lane C's reference in the same PR, or compare only what the pass
is meant to keep, e.g. mass), `make selftest`, and a viewer run with
validation.

**Add a pass.** Add `shaders/<name>.comp` to `ckmpm_add_shaders(...)` in
`CMakeLists.txt`, add a `ComputePipeline` member to `GpuSimulator` (built
from `shaders::<name>_comp` with `set_.layout()` and `sizeof(gpu::SimPush)`),
record it in `record()` inside a timer scope with a barrier before it, and
raise `kMaxScopesPerSubstep` if needed.

**Add a buffer (e.g. bins for G-link / G-coop).** Add `kBind<Name>` and its
GLSL block to `sim_shared.h`, a `Buffer` member to `GpuSimulator` (allocate
in the constructor: nothing is allocated while timing), and a `BindingDesc`
in `bindings()` in `gpu_simulator.cpp`.

**Add a uniform.** Add it to `CKMPM_SIM_UNIFORM_FIELDS` as a `vec4`/`uvec4`
(never a scalar: std140 alignment), update the `static_assert`s and
`make_uniforms`, and the layout test in `tests/test_sim_params.cpp`.

**Add a scene (lane D).** Add a name to `make_scene` (`src/sim/scene.cpp`)
and a test in `tests/test_scene.cpp`; `--scene <name>` and the viewer pick
it up.

## Snapshot format (`.ckps`)

Format version 2 (the last magic byte), little-endian. 64-byte header
`{char magic[8] = "CKPS\0\0\0\2"; uint64 count, step; double time; uint32
kernel, cells, ppc, reserved; double domain, dt}` then float64 arrays
`x[3n], v[3n], F[9n], C[9n]` (matrices column-major). `kernel` is 0 = q,
1 = ck. The loader rejects other versions (version 1 had no configuration
fields) and unknown kernels; `load_snapshot` returns the state and a
`SnapshotInfo`, and `snapshot_mismatch(info, params)` says why a snapshot
cannot be compared with a run (kernel, cells, ppc, domain or dt differ).
Compare only snapshots whose configuration matches. NumPy:

```python
import numpy as np
h = np.fromfile(path, dtype=np.uint8, count=64)
assert bytes(h[:4]) == b"CKPS" and h[7] == 2
n = int(h[8:16].view(np.uint64)[0])
kernel, cells, ppc = h[32:44].view(np.uint32)
domain, dt = h[48:64].view(np.float64)
a = np.fromfile(path, dtype="<f8", offset=64)
x, v = a[:3*n].reshape(n, 3), a[3*n:6*n].reshape(n, 3)
F = a[6*n:15*n].reshape(n, 3, 3).transpose(0, 2, 1)  # column-major -> rows
```

## Error metrics (spec §8)

`compare(test, ref, domain)` in `src/sim/metrics.cpp`:
- position: `sqrt(mean |Δx|²) / domain` ≤ 1e-3
- velocity: `‖Δv‖₂ / max(‖v_ref‖₂, s·sqrt(n))` ≤ 1e-2 with
  `s = velocity_scale(params, derived) = |g|·dt` (the velocity one substep of
  gravity adds). The floor keeps a reference at rest, or a settled scene
  where FP32 noise dominates, from turning noise into an O(1) error.
- F: `‖ΔF‖_F / ‖F_ref‖_F` ≤ 1e-2

`check_validity` reports NaN/Inf and the smallest det F.
