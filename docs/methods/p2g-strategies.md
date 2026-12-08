# P2G strategies: G-link, G-coop, G-cser, S-atom and S-atom-fx

This document describes the P2G transfer strategies implemented for both the
quadratic B-spline (**Q**, 1 grid, 27 nodes/particle) and compact-kernel (**CK**,
2 staggered grids $\mathcal{G}_+, \mathcal{G}_-$, 8 nodes/particle per grid)
kernels (spec §6), plus the G-cser ablation and the G-coop width sweep
(section 6; not in the spec, added to separate G-coop's two ingredients). All
strategies reuse the exact same weight helpers
(`q_weight_1d`, `k1_weight`, `q_base`, `ck_base`, `node_index`) from
`shaders/shared/sim_shared.h` and the precomputed per-particle affine momentum
matrix $A_p$ (`pA[]`) written by `shaders/material.comp`. Only *how* particle
contributions reach grid nodes changes; the underlying MPM equations
(`docs/methods/mpm-equations.md`) are untouched.

---

## 1. Overview of strategies

| Strategy | Flag | Pass flow (P2G portion) | Dispatch geometry | Hardware requirement |
|---|---|---|---|---|
| **G-link** | `--strategy glink` | `material` (linked-list insert) $\rightarrow$ `p2g` (per grid) | `nodes_per_grid` threads / grid (`local_size_x = 64`) | Vulkan 1.3 baseline |
| **G-coop** | `--strategy gcoop` | `bins_clear` $\rightarrow$ `bins_count` $\rightarrow$ `bins_scan` $\rightarrow$ `bins_fill` $\rightarrow$ `p2g` (per grid) | `p2g`: 3D `(nx, ny, nz)` workgroups of `--coop-width` threads (default CK `16`, Q `32`) / grid | Vulkan 1.3 baseline |
| **G-cser** | `--strategy gcser` | same bins as G-coop $\rightarrow$ `p2g` (per grid) | `nodes_per_grid` threads / grid (`local_size_x = 64`) | Vulkan 1.3 baseline |
| **S-atom** | `--strategy satom` | `p2g` (single pass covering all grids) | `num_particles` threads (`local_size_x = 64`) | `VK_EXT_shader_atomic_float` (`shaderBufferFloat32AtomicAdd = VK_TRUE`) |
| **S-atom-fx** | `--strategy satomfx` | `p2g` (int32 fixed-point scatter, single pass covering all grids) $\rightarrow$ `grid_update` (dequantize) | `num_particles` threads (`local_size_x = 64`), merged default or `--fx-no-subgroup` direct | Vulkan 1.3 baseline (subgroup basic/ballot/arithmetic/shuffle-relative for merged) |

### G-link (baseline)
- `material.comp` prepends each particle $p$ into a per-cell singly linked list
  (`bin_head[]`, `bin_next[]`) keyed by `q_base(x_p)` (Q) or `ck_base(x_p, g)`
  (CK, one entry per grid $g \in \{0, 1\}$).
- `shaders/p2g.comp` launches one thread per grid node `ijk`. Each thread walks
  the linked lists of its neighboring base-node cells (up to $3^3 = 27$ cells
  for Q; up to $2^3 = 8$ cells per grid for CK), accumulates `(mom, mass)` in
  registers, and stores `grid[idx] = vec4(mom, mass)`.

### G-coop (contiguous bins + cooperative gather)
G-coop replaces scattered linked-list pointer chasing with contiguous per-bin
particle lists and workgroup-level cooperation:

1. **`shaders/bins_clear.comp`**: zeroes `bin_count[0 .. num_grids * nodes_per_grid - 1]`.
2. **`shaders/bins_count.comp`**: one thread per particle atomically increments
   `bin_count[node_index(0, q_base(x_p))]` (Q) or both
   `bin_count[node_index(0, ck_base(x_p, 0))]` and
   `bin_count[node_index(1, ck_base(x_p, 1))]` (CK).
3. **3-level Blelloch exclusive prefix scan** (`shaders/bins_scan_block.comp` +
   `shaders/bins_scan_add.comp`): runs per grid $g$ sequentially (reusing
   `bin_scan_l1[]` and `bin_scan_l2[]` between grids across `compute_to_compute`
   barriers) with `local_size_x = 128` (`256` elements per workgroup):
   - Level 0 scans `bin_count[g * M .. (g+1)*M - 1]` into `bin_offset`, writing
     block totals into `bin_scan_l1` (and directly into `bin_cursor` when
     `M <= 256`).
   - Level 1 scans `bin_scan_l1` (up to `256` blocks $\rightarrow M \le 65{,}536$,
     covering $32^3$ where $M = 35{,}937$) and writes block totals to
     `bin_scan_l2` when needed.
   - Level 2 scans `bin_scan_l2` (up to `256` blocks $\rightarrow M \le 16{,}777{,}216$,
     covering $64^3$ where $M = 274{,}625$, $128^3$ where $M = 2{,}146{,}689$, up
     to $255^3$).
   - `bins_scan_add` propagates `bin_scan_l2` to `bin_scan_l1`, then `bin_scan_l1`
     to `bin_offset` and `bin_cursor`. All scan dispatches for all grids are
     bracketed inside a single `bins_scan` timer scope per substep.
4. **`shaders/bins_fill.comp`**: one thread per particle atomically increments
   `bin_cursor[b]` and writes particle index `p` into
   `bin_indices[g * num_particles + slot]`.
5. **`shaders/p2g_gcoop.glsl`** (body) **via `shaders/p2g_gcoop_w<W>.comp`**:
   dispatched in 3D as `(nodes_per_axis, nodes_per_axis, nodes_per_axis)`
   workgroups of `W` threads (`1` workgroup per grid node `ijk`). `W` is
   `SimParams::coop_width` (`--coop-width`, 8, 16, 32, 64 or 128; default
   16 for CK and 32 for Q, section 6); each width is its own shader, compiled with
   `CKMPM_COOP_WIDTH = W`, and `p2g_gcoop_shader(W)` picks it. (v1.0.0
   first used a specialization constant, `local_size_x_id`; in SPIR-V 1.6 that
   is `OpExecutionModeId LocalSizeId`, which the Ubuntu 22.04 validation
   layers reject, so the release selftest failed. Same shader code
   otherwise.)
   - The `nbins` neighbour bins (`<= 27` for Q, `<= 8` for CK) are loaded in a
     loop strided by `W` (so `W = 8` or `16` still covers Q's 27 bins), which
     reads `bin_count`, `bin_offset` and the bin coordinates into shared memory
     and flags `shared uint s_any` via `atomicOr` when a bin is non-empty.
   - **Empty-node fast exit**: after a single `barrier()`, if `s_any == 0`, the
     entire workgroup returns immediately without reading `bin_offset`, building
     `s_bin_prefix`, or touching `bin_indices`, `px`, `pv`, `pA`, or `grid`
     (`clear_grid` already zeroed `grid[idx]`).
   - For non-empty nodes, thread 0 builds the
     exclusive prefix sum `s_bin_prefix[0 .. nbins - 1]` and `s_total`, and
     each thread locates its initial bin via upper-bound binary search
     (`find_bin_for_item`), strides across `k = tid, tid + W, ... < total`
     while advancing past any zero-count bins, accumulates `(mom, mass)` in
     registers, reduces over `shared vec4 s_accum[W]`, and thread 0 writes
     `grid[node_index(g, ijk)]`.

### G-cser (contiguous bins, serial gather; ablation)
Same `bins_*` passes as G-coop; `shaders/p2g_gcser.comp` then reads them with
one thread per node, like G-link: each thread loops over its neighbour bins and,
inside each, over `bin_indices[g * N + bin_offset[b] .. + bin_count[b]]`. It
differs from G-link only in the bin layout (contiguous arrays built by
count/scan/fill instead of linked lists) and from G-coop only in the
cooperation (one thread instead of a workgroup per node).

### S-atom (particle-centric FP32 atomic scatter)
- **`shaders/p2g_satom.comp`** requires `#extension GL_EXT_shader_atomic_float : require`
  and `VK_EXT_shader_atomic_float` with `shaderBufferFloat32AtomicAdd = VK_TRUE`.
- One thread per particle loads `x_p`, `v_p`, and `A_p` once, then scatters
  `(mom, mass)` directly into `grid[idx].x/.y/.z/.w` via `atomicAdd` over the
  particle's 27 stencil nodes (Q) or both staggered grids' 8 stencil nodes each
  (CK, 16 nodes total in one dispatch).
- No `bin_*` buffers or auxiliary passes are used by S-atom's P2G pass.

### S-atom-fx (S-atom with fixed-point integer atomics)
Merged in PR #49. S-atom needs float atomic add, which Iris Xe
lacks (§2); 32-bit integer `atomicAdd` on storage buffers is core Vulkan.
`--strategy satomfx` (`Strategy::SAtomFx`) runs S-atom's scatter with
integers.
- **Encoding** (`shaders/p2g_satom_fx.glsl`): every contribution is rounded to
  a multiple of `1/S`, `S = 2^n` (`--fx-scale-log2 n`, default 18, in
  `sim.material.w`), and added with integer `atomicAdd` into the same `grid[]`
  buffer read as `ivec4` (an all-zero `vec4` from `clear_grid` is an all-zero
  `ivec4`). Mass is stored in particle masses (the weight `w`), momentum in
  particle mass * m/s (`w * (v_p + (A_p / m_p) d_ip)`), so the values have the
  same size at every resolution. `grid_update.comp` reads the integers,
  multiplies by `m_p / S` and writes floats back before anything else reads
  the grid.
- **Reproducible:** integer addition is associative, so node sums do not
  depend on thread order: a run gives the same bytes every time (G-link and
  float S-atom do not). Merged and direct must also give the same bytes, so
  every float operation that feeds a rounded value is `precise` (base node,
  weights, `d_ip`, momentum, the scaling in `to_fixed`; the shader uses
  precise copies of the `sim_shared.h` weight helpers): no driver may
  contract a multiply and an add into a fused multiply-add in one variant and
  not the other, since a one-ulp difference can round to another integer.
  Compound SPIR-V ops are written out: `precise` puts `NoContraction` on an
  `OpMatrixTimesVector`, but that does not say how the driver expands it into
  multiplies and adds. On the RTX 3050 (NVIDIA 610.91) the merged Q pipeline
  evaluated `A_units * d_ip` with FMAs and the direct one did not: one lane
  now and then rounded to the neighbouring integer, a node differed by
  exactly 1 unit in a momentum channel (never mass), and merged and direct
  diverged from step 220 (`clustered` 32^3). Found by running both P2G
  variants on the same state each substep and comparing the int grids, and
  by re-evaluating the lanes on the CPU: only the fused form reproduces the
  merged grid. With `A_units[0] * d.x + A_units[1] * d.y + A_units[2] * d.z`
  the SPIR-V has no `OpMatrixTimesVector` and merged == direct on the RTX
  3050 (16 scene/kernel/length cases, P2G grids equal every substep over
  1000 steps) and on Iris Xe (8 cases, 1000 steps). Making the weight setup
  `precise` alone did not fix it. Cost: within noise on both GPUs (RTX 3050
  paired runs at 128^3: -0.1 %; Iris Xe: ratios 0.93-1.06).
- **Exact mass:** rounding each weight separately lost mass (many Q weights
  are tiny products that round to 0; selftest grid-mass error 3.8e-6 after 200
  steps). Each particle gives `S - sum(rounded weights)` to its heaviest node,
  so it deposits exactly `S` per grid: grid-mass error 1.4e-9 (what is left is
  the float sum on readback).
- **Range:** int32 holds +-2^(31-n) per node component (+-8192 at n = 18).
  `grid_update` counts node updates with a component `>= 2^30` in magnitude or
  a negative mass (`fx_overflow`, printed by `--run`, which then fails). Sums
  are exact modulo 2^32, so only a node's true total matters, and a wrap goes
  unflagged only if it exceeds 1.5 * 2^31. One contribution is clamped to
  `2^30` steps (float-to-int of a larger value is undefined). Headroom
  measured on Iris Xe, 1500 steps of every scene at 32^3 and 64^3 (both
  kernels) and `clustered` 128^3: no flags up to n = 22; the first at n = 24
  (`clustered`). The default 18 leaves >= 16x before a flag, >= 32x before a
  wrap.
- **Subgroup merge** (default; `--fx-no-subgroup` turns it off, ablation:
  `p2g_satom_fx_direct.comp`): lanes whose stencil starts at the same base
  node touch the same nodes, so they add their rounded contributions with
  `subgroupAdd` and one lane issues the atomics. The subgroup counts the runs
  of equal base nodes along its lanes; with at most 8 it merges one base node
  per round, otherwise (one particle per cell, `uniform`) every lane uses
  direct atomics. Particles are stored in spatial order (`clustered` writes
  each cell's 64 particles together), so subgroups are usually coherent.
  Needs subgroup basic/ballot/arithmetic/shuffle-relative in compute
  (`GpuContext::subgroup_merge()`; both target GPUs have them).
- **Intel compiler note:** a first version recomputed every node's
  contribution in each merge round; Mesa compiled it at SIMD8 (5,661
  instructions) instead of SIMD16, which made the direct fallback 30 % slower
  on `uniform`. Computing each contribution once and running the rounds per
  node compiles at SIMD16 without spills (`INTEL_DEBUG=cs`).
- **Checks** (Iris Xe, debug and release): selftest vs G-link after 1 step
  (identical) and 200 steps (position 1.2e-5, velocity 6.8e-5 for Q: a 10x
  wider tolerance than FP32 reordering, `kTol200StepsFx`); `satomfx_bitwise`
  (two merged runs and a direct run of `clustered`, 100 steps, bit-identical);
  `satomfx_overflow_detect` (n = 28 trips the counter); GPU vs CPU reference,
  `block`, 2000 steps, both kernels: PASS with errors the size of G-link's
  (Q position 3.6e-5 vs G-link 7.7e-5); validation with the shader-access
  heuristic: 0 errors. (`clustered` fails the 2000-step CPU check from step
  1950 with G-link too: four colliding clumps let FP32 and FP64 drift apart.)
- **Measured speed (5-block campaigns, 2026-12-08):**
  - **Iris Xe** (`docs/results/2026-12-08-intel-iris-xe-linux-campaign/`):
    S-atom-fx is the fastest plain strategy in all 16 case × kernel cells
    (1.07–2.01× faster than G-link, peaking at `clustered` 32^3 CK 0.3718 vs
    0.7485 ms). Subgroup-merged wins `block`, `clustered` and `jelly` (10/16
    cells); direct wins all 6 `uniform` cells.
  - **RTX 3050** (`docs/results/2026-12-08-rtx3050-laptop-windows-final/`,
    with NVIDIA dedicated grid memory, `docs/methods/gpu-memory.md`):
    S-atom-fx wins 7 of 16 cells (merged or direct by scene), float S-atom wins
    5 (`clustered` 64^3 CK, `clustered` 128^3 Q/CK, `block` 32^3 Q, `jelly`
    32^3 CK), and G-link wins 4 (`block` 32^3 CK, `uniform` 64^3 CK, `uniform`
    128^3 Q/CK). Best vs G-link: 1.00–2.74×.

---

## 2. S-atom feature detection and device support

In `src/gpu/context.cpp`, `GpuContext::create` explicitly checks:
1. Whether the `VK_EXT_shader_atomic_float` device extension is present.
2. Whether `VkPhysicalDeviceShaderAtomicFloatFeaturesEXT::shaderBufferFloat32AtomicAdd`
   is `VK_TRUE` via `vkGetPhysicalDeviceFeatures2`.

Only when both hold is `VK_EXT_shader_atomic_float` enabled on the logical
device and `GpuContext::float32_atomic_add()` returns `true`. If `Strategy::SAtom`
is requested when `float32_atomic_add()` is `false`, `GpuSimulator::create`
throws `std::runtime_error` naming the missing feature and the device name, and
never falls back to another strategy. The `p2g_satom.comp` shader module is
only instantiated when `params.strategy == Strategy::SAtom`.

Observed on this project's test devices (Mesa 26.3.1):
- **Intel Iris Xe (`TGL GT2`, Mesa ANV 26.3.1)**: advertises the
  `VK_EXT_shader_atomic_float` extension, **but `shaderBufferFloat32AtomicAdd = false`**.
  Checking only extension presence would misdetect support and fail validation/pipeline
  creation; querying the feature struct correctly disables S-atom and rejects it cleanly.
- **`llvmpipe` (Mesa 26.3.1)**: reports `shaderBufferFloat32AtomicAdd = true`,
  allowing full end-to-end validation of S-atom with synchronization validation on
  the dev machine.
- **RTX 3050 Laptop**: supports `shaderBufferFloat32AtomicAdd = true` (target device
  for S-atom benchmarking).

---

## 3. GPU memory footprint

Let $N$ be `num_particles`, $G \in \{1, 2\}$ be `num_grids` (Q: 1, CK: 2), and
$M = (\text{cells} + 1)^3$ be `nodes_per_grid`. Because `material.comp` is
shared across strategies and still writes `bin_head` / `bin_next`, all
strategies allocate the baseline buffers ($176 + 176 N + 4 G N + 20 G M$ bytes,
plus 24 bytes of 4-byte descriptor placeholders for unused G-coop bindings on
G-link / S-atom). G-coop adds $12 G M + 4 G N + 4(\lceil M/256 \rceil + \max(\lceil \lceil M/256 \rceil / 256 \rceil, 1))$ bytes.

Concrete buffer totals for the core `uniform` / `clustered` sizes ($N = 2 \cdot \text{cells}^2 \cdot 8$):

| Resolution | $N$ | $M$ | Q G-link / S-atom / S-atom-fx | Q G-coop | CK G-link / S-atom / S-atom-fx | CK G-coop |
|---|---:|---:|---:|---:|---:|---:|
| $32^3$ | 16,384 | 35,937 | 3.50 MiB | 3.97 MiB | 4.25 MiB | 5.19 MiB |
| $64^3$ | 65,536 | 274,625 | 16.49 MiB | 19.89 MiB | 21.98 MiB | 28.77 MiB |
| $128^3$ | 262,144 | 2,146,689 | 85.95 MiB | 111.54 MiB | 127.89 MiB | 179.06 MiB |

On NVIDIA GPUs (`vendorID == 0x10DE`), `grid[]` is allocated as a dedicated
`VkDeviceMemory` rather than suballocated in VMA's 32 MiB block; see
`docs/methods/gpu-memory.md`.

---

## 4. FP32 summation-order caveat and selftest tolerances

Because IEEE-754 FP32 addition is not associative, changing the order in which
particle contributions are summed into each grid node produces ULP-level
differences that grow as elastic waves propagate:
- **G-link** walks particles in reverse linked-list insertion order per cell.
- **G-cser** walks each bin in forward contiguous order (fill order, which
  depends on atomic scheduling).
- **G-coop** strides `W` threads in forward contiguous bin order and reduces via a
  binary tree in shared memory.
- **S-atom** accumulates in hardware atomic execution order across concurrent
  particles.
- **S-atom-fx** accumulates in fixed-point int32 (associative modulo $2^{32}$),
  so repeated runs, merged vs direct, and fused vs per-grid are bitwise
  identical on both GPUs (with `precise` and explicit column-by-scalar matrix
  products in `shaders/p2g_satom_fx.glsl`).

`src/gpu/selftest_strategies.cpp` verifies both kernels (`q`, `ck`) on the
$32^3$ `block` scene against G-link, for G-coop at widths 32, 8 and 128,
G-cser and (where supported) S-atom, at:
- **1 step**: `pos_rmse_norm <= 1e-6`, `vel_rel_l2 <= 1e-5`, `F_rel_fro <= 1e-5`,
  grid mass conservation `max_rel_err < 1e-5`.
- **200 steps**: `pos_rmse_norm <= 1e-5`, `vel_rel_l2 <= 1e-4`, `F_rel_fro <= 1e-4`,
  grid mass conservation `max_rel_err < 1e-5`.
- **3-level scan (`cells = 41`, $M = 74{,}088 > 65{,}536$)**: 1-step G-coop vs
  G-link within the 1-step tolerance, exercising all 3 scan levels.

---

## 5. Deviations from the design spec

1. **3D workgroup dispatch and the default width 32 for G-coop**:
   Vulkan guarantees `maxComputeWorkGroupCount[0] >= 65535` (and `llvmpipe`
   enforces `65535` on all three axes), whereas $64^3$ has $M = 274{,}625 > 65{,}535$
   grid nodes. Dispatching `(nodes_per_axis, nodes_per_axis, nodes_per_axis)` in
   3D keeps every axis within `<= 65535` on all devices (validated up to $256^3$
   in `GpuSimulator::create`). The default width `kCoopWorkgroupSize = 32`
   matches the 32-thread warp/subgroup width and the neighbor-bin upper bound
   (`<= 27` for Q, `<= 8` for CK); the spec fixes no width, so it is swept
   (section 6), and since 2026-12-06 CK defaults to 16.
2. **`material.comp` retains G-link bin insertion on all strategies**:
   `material.comp` is owned outside this lane and continues to insert into
   `bin_head`/`bin_next` on G-coop and S-atom. This adds a small fixed cost to
   the `material` pass (and keeps `bin_head`/`bin_next` allocated) across
   strategies; splitting `material.comp` per strategy is left as a clean future
   optimization if desired, and does not affect `p2g` pass comparisons.
3. **S-atom runs both CK grids in a single dispatch**:
   Rather than dispatching `p2g_satom` twice (once per grid), the shader loops
   `g = 0, 1` after loading particle state (`x_p`, `v_p`, `A_p`) once, halving
   particle-attribute memory traffic for CK.
4. **S-atom uses native `atomicAdd` on `vec4 grid[]` directly**:
   GLSL with `GL_EXT_shader_atomic_float` supports `atomicAdd(grid[idx].{x,y,z,w}, ...)`
   directly on `vec4` SSBO elements (verified with `glslc` and `spirv-val` for
   `vulkan1.3`), so no auxiliary uint-encoded conversion pass is needed.

---

## 6. Ablations: G-cser and the G-coop width

The 2D prototype (`~/Tmp/mpm_profile/reports/cooperative-bounded/REPORT.md`)
compared linked serial, contiguous serial and cooperative gather at widths 16,
64 and 128; the spec kept only G-link and G-coop (at an unstated width). Two
ablations restore that comparison in 3D:

- **G-cser vs G-link** isolates the bin layout (contiguous vs linked list,
  including the cost of count/scan/fill).
- **G-coop vs G-cser** isolates the cooperation (a workgroup per node vs one
  thread).
- **G-coop at `W` = 8, 16, 32, 64, 128** finds the best width per kernel and
  occupancy.

Benchmark labels in `scripts/bench/run_bench.py --strategies`: `gcser`,
`gcoop<W>` (`gcoop` alone is `W = 32`). Results:
`docs/results/2026-12-05-p2g-ablations-iris-xe/`.

**Default width (decision, 2026-12-05): kept at `W = 32` for both kernels.**
On Iris Xe the best widths were 8-16 for CK and 16-32 for Q
(`docs/results/2026-12-05-p2g-ablations-iris-xe/`), so a per-kernel default
(CK 16, Q 32) is the candidate change. It is deferred until the RTX 3050 run:
if that GPU also prefers narrower widths for CK, switch the default
(`SimParams::coop_width`, `kCoopWorkgroupSize`) per kernel; if it disagrees,
keep 32 and report the best width per device instead. Headline comparisons
already pick each kernel's best measured width (`report.md` section 3), so
the default only matters for runs that do not sweep it.

RTX 3050 result (2026-12-06,
`docs/results/2026-12-06-rtx3050-laptop-windows-ablations/` — note: its absolute
timings predate the NVIDIA dedicated-grid fix and are superseded by
`docs/results/2026-12-08-rtx3050-laptop-windows-final/`): Q is again
fastest at W = 32; CK's best width is 8-16 on 3 of 4 cases but W = 16 is
within 2.5 % of W = 32 everywhere (and 2.4 % slower on `clustered@64`), and
G-coop is never CK's best strategy on that GPU. So the RTX 3050 neither
needs nor objects to a CK default of 16. The Iris Xe rerun on the same code
(`docs/results/2026-12-06-intel-iris-xe-linux-rerun/`) reproduced CK's 8-16
(W = 32 19-51 % slower than CK's best).

**Default width (decision, 2026-12-06): per kernel, CK 16, Q 32**
(`default_coop_width(Kernel)` in `src/sim/sim_params.hpp`). `--coop-width`
still overrides it. `SimParams::coop_width` itself stays
`kCoopWorkgroupSize = 32`; the CLI and the viewer fill in the per-kernel
default when `--coop-width` is not given. The benchmark label `gcoop` keeps
meaning `W = 32` (`run_bench.py` passes `--coop-width 32`), so the label
means the same in results from before and after this change; a CK G-coop run
without `--coop-width` is labelled `gcoop16`.

## 7. Init-time selector (`--strategy select`)

Spec §9 stretch: an init-time selector within 5 % of the best fixed strategy
per scene, including its own overhead. Code: `src/sim/strategy_select.*`,
used by `run_sim` (`--run` only; the viewer keeps a fixed strategy).

- **Candidates:** G-link, G-coop at width 16 and 32, S-atom when the device
  has `shaderBufferFloat32AtomicAdd`, S-atom-fx with direct atomics, and
  S-atom-fx with subgroup merge when the device has the subgroup operations it
  needs. G-cser and widths 8/64/128 are left out to keep the overhead down:
  G-cser lost to G-link in all 8 ablation cases, and 16 and 32 were the best
  widths for CK and Q on Iris Xe (§6). Both S-atom-fx variants are
  candidates (added 2026-12-08) because the faster one depends on the scene:
  in the 2026-12-08 5-block runs on Iris Xe merging won `block`, `clustered`
  and `jelly` and direct won `uniform`, and S-atom-fx was the fastest fixed
  strategy in all 16 cases there, so a selector without it could not come
  near the best fixed strategy on that GPU. Probe lines and the `--bench`
  JSON tell them apart (`satomfx (merged)` / `(direct)`, `fx_subgroup`).
- **Schedule:** one simulator per candidate from the initial state, all alive
  together (so selection needs that much GPU memory). Then:
  1. warm-up, untimed for the choice: the first candidate runs batches of 8
     substeps until 100 ms of GPU time (at most 256 substeps). Without it, the
     first candidate probed lost: on Iris Xe the first ~10 substeps of a run
     take 1.5–1.7 ms each on `uniform@32` Q, against 0.55 ms (G-link) later,
     and a first version without warm-up picked G-coop there although G-link
     is 1.6x faster over 200 steps;
  2. 3 rounds; each round times 8 substeps of every remaining candidate in
     turn (one submission, GPU timestamps). After round 1, candidates slower
     than 1.5x the best are dropped;
  3. the candidate with the lowest per-round minimum wins; its simulator is
     reset to the initial state and used for the run, the others are freed.
- **Overhead** = GPU time of all warm-up and probe substeps (`gpu_ms`), and wall
  time of the whole selection including creating every candidate's pipelines
  and buffers (`wall_ms`). Both are printed and written to the bench JSON.
- **Limits:** the choice is made on the initial state; a scene that changes a
  lot (particles settling into clusters) could favour another strategy later.
  The selector does not re-check.
