# Design: CK-MPM vs Quadratic MPM on Laptop GPUs: Speed, Accuracy, and Choosing the P2G Strategy

Date: 2026-12-04 · Status: draft for approval
Course: 2110479 Computer Graphics term project (5 weeks, team ≤4; template 2026)

## 1. Intent

Build a complete 3D GPU MPM simulator + viewer in C++/Vulkan that reproduces, in
reduced form, the core claim of **CK-MPM** (Liu, Wang, Li — *CK-MPM: A
Compact-Kernel Material Point Method*, ACM TOG 44(4), SIGGRAPH 2025,
doi:10.1145/3731155; code: github.com/Simulation-Intelligence/CK-MPM, Apache-2.0):

> A C²-continuous compact kernel on two staggered grids gives faster runtime and
> less numerical diffusion than quadratic B-spline MPM.

The research question (one question; its second sentence is a sub-question
that serves the first):

> **On laptop GPUs (Intel Iris Xe, RTX 3050 Laptop), how much simulation time does
> CK-MPM save over quadratic MLS-MPM at matched resolution, and what does it cost
> or gain in accuracy? Because the fastest particle-to-grid (P2G) strategy
> changes with scene, GPU and kernel, we also ask how close a selector that
> briefly times each strategy at start-up comes to the best fixed strategy, and
> how long a run must be to repay its cost.**

Why this framing (decided with the user): the course requires a 2024–2026
SIGGRAPH/TOG anchor that the project clearly follows, and warns against
promising several large techniques. The earlier "workload-aware transfer
selector" had no recent anchor; it becomes the performance-engineering vehicle
and a stretch goal, not the headline.

**Update 2026-12-07 (user decision, before v1.1.0):** the research
question and title now also name the P2G strategy choice. This sub-question
supports the CK-vs-Q comparison, whose headline uses each kernel at its best
strategy, and the best strategy changes with scene, GPU and kernel. It does
not replace the anchor: CK-MPM stays the research anchor, and §4's rejection
of option B stands. The selector that was built times each candidate strategy
at start-up (`docs/methods/p2g-strategies.md` §7); it is not the
statistics-based rule of the original proposal. The success criteria in §9
are unchanged: the selector's within-5 % target stays a stretch target.

## 2. Goals, non-goals, anti-goals

**Goals**
1. 3D explicit MLS-MPM (APIC) with compressible neo-Hookean elasticity, two
   interpolation kernels selectable at startup:
   - **Q**: quadratic B-spline, one grid, 27 nodes/particle.
   - **CK**: compact kernel 𝒦₁(x)=1−|x|+sin(2π|x|)/(2π) for |x|<1, else 0;
     3D kernel = product over axes; two grids 𝒢₊, 𝒢₋ offset by ±Δx/4 from the
     conceptual grid 𝒢₀; each particle touches the 8 nodes of its cell on each
     grid (16 nodes). P2G, grid update/forces and G2P run on both staggered grids
     as in the paper.
2. GPU per-pass timestamps for every compute and graphics pass, from day one.
3. CPU reference (C++, double precision, single-thread) for both kernels, used to
   validate GPU results.
4. Performance engineering on the measured bottleneck (expected: P2G, as in the
   2D prototype `~/Tmp/mpm_profile`), with before/after numbers.
5. Real-time 3D viewer (particle sphere impostors) and the course deliverables
   (report, video, page, demo).
6. Same code runs on both GPUs.

**Non-goals**: plasticity/sand/fluids/fracture, implicit integration, sparse
grids, multi-GPU, G2P2G kernel fusion à la Wang et al. 2020 (stretch only),
surface reconstruction (stretch only), the paper's full scene suite.

**Anti-goals** (failure even if it "works")
- Calling something CK-MPM that isn't verified against the paper's equations
  and, where compatible, the authors' Python/Taichi code.
- Speedups that come from a different dt, fewer substeps, rendering on/off
  differences, or CPU encoding overhead rather than the method.
- Judging correctness by how it looks.
- Pooling both GPUs into one average.

## 3. Constraints

- Vulkan 1.3, GLSL → SPIR-V (shaderc already linked), no engine. Validation +
  synchronization validation on throughout development.
- Existing repo: CMake + Ninja, SDL3, volk, glm, shaderc; tutorial triangle in
  `src/application.cpp`. CMake currently sets C++26; the proposal says C++23 —
  use **C++23** (builder may keep 26 if both toolchains are fine).
- Add VMA and vk-bootstrap (template recommends them).
- Iris Xe has **no FP32 atomics**; RTX 3050 has `VK_EXT_shader_atomic_float`.
  Every path that is the cross-device baseline must work without float atomics.
- **Cross-platform (user decision 2026-12-04):** the RTX 3050 machine runs both
  Windows and Linux; Iris Xe runs Linux. Build and run on Windows (MSVC, x64) and
  Linux (GCC/Clang). Report each (GPU, OS, driver) combination separately.
- **Delivery (user decision 2026-12-04):** only the finished project is
  submitted; no phased D1/D2 hand-ins. Aim for the final scope directly; the
  W1–W5 plan below is internal pacing only.
- Release artifacts: Windows x64 `.zip`, Linux x86_64 `.tar.gz`, built by CI on
  version tags.

## 4. Approaches considered

| | Core idea | Trade-off | Decision |
|---|---|---|---|
| **A** | CK-MPM vs quadratic is the research question; P2G strategy is the perf-engineering work; selector is stretch | Less novel, but the anchor clearly fits, one idea, doable in 5 weeks | **Chosen** |
| B | Workload-aware P2G selector is the core; CK-MPM a side comparator | More research-y, backed by prototype data (22–25 % hindsight gain), but anchor looks bolted-on and scope = several big techniques | Rejected for the course; candidate follow-up for SIGGRAPH SRC |
| C | Drop CK-MPM, anchor elsewhere | No 2024–2026 GPU-MPM scheduling paper found | Rejected |

## 5. Simulation design

Per substep (both kernels share the structure; CK runs grid passes on 𝒢₊ and 𝒢₋):

```
clear grid(s) + bin counters
material: P = ∂Ψ/∂F (neo-Hookean), build bins            (fused, as in prototype)
[bin prefix scan + fill]                                   (only for contiguous strategies)
P2G   (strategy-selectable, see §6)
grid update: normalize momentum, gravity, boundaries, pinned nodes
G2P   + APIC C, F update, advect
(optional) stats reduction
render (separate, not in timed sim runs)
```

- **Units/material**: SI; E, ν, ρ configurable; scene volume / particle count →
  reference volume (as in prototype, so density sweeps preserve total mass).
- **Matched comparison**: Q and CK use the same Δx (same 𝒢₀ cell size), same
  particles, same dt, same simulated duration. dt from a conservative elastic CFL
  for the stricter of the two kernels. A second comparison at matched *accuracy*
  (CK at coarser Δx) is a stretch.
- **Boundaries**: slip walls on the domain box; cantilever pins nodes left of a
  plane. CK pins/boundaries are applied on both staggered grids.
- **Precision**: FP32 on GPU, FP64 on CPU reference.

### GPU resources
SSBOs: particle x, v, F, C (SoA, vec4-aligned), mass/volume; per grid: mass,
momentum (CK: two grids); bin heads/next (linked) or counts/offsets/indices
(contiguous); stats scratch; timestamp query pool + readback buffer; render
uniforms. All allocated before timing (VMA).

### Synchronization
Compute→compute memory barriers (synchronization2) between dependent passes;
compute→vertex barrier before drawing particles; timestamps with
`vkCmdWriteTimestamp2` around each pass. Simulation command buffers for a batch
of substeps are **recorded once and resubmitted** (avoids the CPU encoding cost
that dominated small cases in the wgpu prototype); this is applied to every
variant, so it is hygiene, not a claimed speedup.

## 6. Performance engineering: P2G strategy

Bottleneck expected from the prototype profile: P2G gather was the largest GPU
stage (2D, Iris). Procedure: profile Q and CK with the baseline → identify the
largest pass → apply fixes one at a time → report before/after per pass.

P2G strategies (each implemented for both kernels):

| ID | Strategy | Devices | Notes |
|---|---|---|---|
| G-link | Linked-list bins, one thread per node, serial gather | both | Portable baseline (prototype default). Q: node visits 27 neighbor cells; CK: 8 per grid |
| G-coop | Contiguous bins (count/scan/fill), one workgroup per node, shared-memory reduction | both | Prototype winner on dense/clustered layouts |
| S-atom | One thread per particle, float atomic add | RTX only | Standard GPU-MPM approach; "strongest fixed strategy" on RTX can't be claimed without it |

**Headline Q-vs-CK comparison (decision):** report Q vs CK under *every*
strategy; the headline number compares each kernel at its own best strategy per
device. G-link-only numbers overstate CK (8 vs 27 cell visits per node is a
gather-layout effect, not the paper's effect); the RTX S-atom comparison is the
one closest to the paper's own baseline and is called out as such.

Optional (stretch): particle sorting by cell before scatter; G2P2G fusion;
initialization-time strategy selection from occupancy statistics (the old
proposal's selector), reported with its own overhead.

## 7. Scenes

All procedural (no third-party assets).

1. **Cantilever beam** (accuracy + timing): elastic beam pinned at one end,
   under gravity. Small-deflection variant for analytic comparison.
2. **Jelly drop / impact** (visual + diffusion): elastic cube dropped on floor;
   kinetic + elastic energy over time.
3. **Uniform / clustered blocks** (scheduling probes): same N, different
   occupancy, to exercise P2G strategies.

Sizes: 16,384 particles on 32³, 65,536 on 64³ (core); 262,144 on 128³ where
memory permits (stretch). Particles per cell fixed (8 default) unless sweeping.

## 8. Evaluation

**Quality**
- GPU vs CPU reference (same kernel), at declared checkpoints: normalized
  position RMSE (by domain length) ≤ 1e-3, relative velocity L2 ≤ 1e-2,
  relative F Frobenius ≤ 1e-2. Long trajectories may diverge chaotically (seen in
  the prototype); report first-violation step rather than loosening tolerances.
- CK implementation vs authors' Python/Taichi CK code on a shared simple scene
  where the formulations match (their Python version is PIC — compare the
  kernel/weights and a PIC run if APIC can't be matched; document exactly what
  was compared).
- Physical accuracy: cantilever static tip deflection vs Euler–Bernoulli
  δ = qL⁴/(8EI) in the small-deflection regime, under grid refinement, Q vs CK.
- Numerical diffusion: energy (kinetic + elastic + gravitational) decay of an
  oscillating beam/jelly, Q vs CK (paper claims CK is less diffusive).
- Validity: no NaN/Inf, det F > 0, relative mass error ≤ 1e-4.

**Performance**
- GPU ms per pass (timestamps), completed ms/substep, simulated s per wall s,
  rendering ms/frame at 1080p measured separately (sim and render never mixed in
  one number), memory use.
- Paired, randomized blocks with warm-up (reuse the prototype's protocol and
  Python report scripts as a starting point). Record GPU, driver, power mode,
  host for each device. Report per device, never pooled.

**Ablations** (≥2 required)
1. Kernel: Q vs CK (same Δx, dt, strategy).
2. P2G strategy: G-link vs G-coop (vs S-atom on RTX), per kernel.
3. Resolution/particle count scaling (32³ → 64³ → 128³).

**Failure cases**: report where CK is not faster, where coop loses (prototype:
uniform layouts), and any divergence from reference.

## 9. Success criteria

| Metric | Minimum | Stretch |
|---|---|---|
| CK vs Q completed sim time (same Δx, dt, strategy) | ≥10 % lower ms/substep on both GPUs at 64³ | ≥1.3× on at least one GPU |
| Perf engineering | Best P2G strategy ≥1.2× faster P2G pass than G-link on ≥1 scene per GPU, before/after table | Init-time selector within 5 % of best fixed per scene, incl. overhead |
| GPU vs CPU agreement | Thresholds in §8 at declared checkpoints, both kernels | Every step of the 500-step beam |
| Physical accuracy | Cantilever deflection error reported for Q and CK under refinement | CK error ≤ Q error at equal Δx; lower energy diffusion |
| Validity | No NaN/inverted particles; mass error ≤1e-4 | — |
| Real-time viewer | ≥30 fps at 1080p with 65,536 particles on RTX (sim + render) at a fixed 8 substeps/frame; viewer shows substeps/frame and simulated-time/real-time ratio | 60 fps; 262,144 particles |
| Delivery | Both GPUs run; one-command build; no validation errors | — |

Missed targets are reported, not hidden.

## 10. Team roles and weekly plan

| Member | Owns |
|---|---|
| A | Vulkan core: device/queues, VMA, timestamps, barriers, command-buffer reuse, profiling, RenderDoc |
| B | MPM math: Q and CK kernels, staggered grids, material, P2G strategies |
| C | CPU reference, validation harness, accuracy experiments, benchmark protocol/reports |
| D | Viewer (impostor rendering, camera, UI for kernel/strategy toggles), scenes, build, video, page |

| Week | A | B | C | D |
|---|---|---|---|---|
| W1 | Skeleton: compute pass + timestamps + validation | Equation spec for Q and CK (from paper + authors' code) | CPU reference Q; error definitions | Build (VMA, vk-bootstrap), scene generator |
| W2 | Buffers, barriers, recorded command buffers | GPU Q with G-link | CPU reference CK; CPU/GPU compare tool | Particle viewer |
| W3 | Per-pass profiling, RenderDoc capture | GPU CK with G-link | First Q-vs-CK timing + agreement table | **D2 demo** |
| W4 | Cross-device fixes; S-atom path on RTX | G-coop for both kernels | Ablations, accuracy (beam, energy), authors'-code cross-check | Video draft, page |
| W5 | Validation clean-up, v1.0 tag | Method write-up, limitations | Final tables, failure cases | Video, page, presentation |

Cut order if behind: selector → 128³ → S-atom → G-coop for CK. Never cut: CK
correctness checks, CPU reference, per-pass timing, both GPUs.

## 11. Risks and Plan B

- **CK staggered-grid details wrong** → equation spec reviewed against paper and
  authors' code in W1; kernel weights unit-tested (partition-of-unity behaviour
  as the paper defines it, symmetry, compact support).
- **CK not faster on our GPUs** (paper's CUDA speedup vs optimized baseline was
  modest) → that is a valid, reportable result; per-pass breakdown explains why
  (two grids double grid-pass cost while P2G/G2P touch fewer nodes).
- **Iris too slow at 64³** → report 32³ on Iris, both sizes on RTX.
- **Long-run trajectory divergence** → checkpoint-based comparison and saved
  first-violation states (prototype already has this pattern).

## 12. Left to the builder

File/module layout; GLSL vs Slang (default GLSL); workgroup sizes; exact bin
layouts; report-script language (Python, reusing prototype scripts).
Decided by the user: C++23, Dear ImGui for dev UI, GitHub Actions CI + tagged
releases, Makefile shortcuts, `compile_commands.json` for LSP. Project setup is
planned in `docs/target/plans/2026-12-04-project-init.md`.

## 13. AI use and ethics

Keep an AI-use log (research, code, testing, writing) with human corrections;
every member must be able to explain submitted code. All scenes procedural;
record licenses (CK-MPM code Apache-2.0, VMA MIT, vk-bootstrap MIT, SDL3 zlib,
glm MIT); cite the paper and Gao et al. 2018 / Wang et al. 2020 as background.
