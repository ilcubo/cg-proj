# Workload Aware 3D MPM on Vulkan with a Target of 10 Percent Lower Simulation Time

**2110479 Computer Graphics — Term Project Proposal, 2026**  
**Duration:** 5 weeks · **Implementation:** C++23, Vulkan 1.3+, GLSL → SPIR-V  
All performance figures below are proposed targets, not measured results.

## 1 Team

Proposed four-member allocation; combine roles for a smaller team. Insert names/IDs and track contributions through commits.

| Member | Name and student ID | Responsibility |
| --- | --- | --- |
| A | To be completed | Vulkan core, GPU resources, synchronization, profiling |
| B | To be completed | MPM equations, transfer kernels, workload selector |
| C | To be completed | CPU reference, baseline qualification, evaluation and QA |
| D | To be completed | 3D viewer, scene generation, reproducible build, video and page |

## 2 Problem

Particle-to-grid transfer in 3D MPM distributes particle mass and momentum onto a grid. Uneven particle distributions can leave some nodes with little work and others with long contribution lists. Assigning one thread per node is simple, while cooperative gathering shares a node’s work across a workgroup but adds indexing and reduction costs.

We will investigate whether an inexpensive distribution-based rule can select a better transfer strategy than a single fixed configuration. The intended users are developers of interactive deformable-body simulations. Evaluation will use Intel Iris Xe and an NVIDIA RTX 3050 Laptop GPU, with the same Vulkan implementation on both. The deliverable is a complete GPU simulation and visualization demo; timed simulation tests will disable rendering.

## 3 Research anchor

**Liu, Wang, and Li, CK-MPM: A Compact-Kernel Material Point Method, ACM TOG 44(4), SIGGRAPH 2025.** [Paper](https://doi.org/10.1145/3731155) · [Authors’ implementation](https://github.com/Simulation-Intelligence/CK-MPM).

**What we will implement:** a limited explicit elastic version of the paper’s compact-kernel dual-grid formulation as a fixed-method comparator, alongside quadratic affine MPM. This provides a concrete reproduction component rather than using the paper only as background. The principal extension is an execution study: serial versus cooperative gathering and a simple strategy selector, initially within the quadratic formulation. Applying the selector to CK-MPM is a stretch goal. Kernel changes and scheduling changes will be evaluated separately because they can affect numerical behavior differently.

**What we exclude:** the full paper’s material and scene suite, implicit solving, sparse-grid optimization, multi-GPU simulation, adaptive resolution, and production rendering. The implementation uses a shared explicit elastic material model. Cooperative transfer does not change that model or the selected interpolation equations. Older GPU MPM optimization work, including [Gao et al. 2018](https://doi.org/10.1145/3272127.3275044), will inform baseline design but is not the required recent anchor.

## 4 Success criteria

Performance is measured at identical initial states, timestep, and simulated duration within each formulation. A rendered frame will report its number of simulation substeps, so frame rate cannot conceal reduced simulation work.

| Metric | Minimum target | Stretch target |
| --- | --- | --- |
| Completed simulation time | ≥10% reduction on one declared workload on each GPU versus linked serial, including preprocessing | ≥10% reduction in suite geometric-mean time versus the strongest fixed strategy on each GPU |
| Selector quality | No more than 5% suite slowdown versus the strongest fixed strategy; disclose every regression | Improve over choosing once on an evolving scene, including switching overhead |
| Numerical agreement | Quadratic optimized paths: normalized position RMSE ≤1e-3, relative velocity L2 ≤1e-2, relative deformation Frobenius error ≤1e-2 at declared checkpoints | Meet these bounds at every step of a longer trajectory |
| Physical validity | No nonfinite or inverted particles; relative total mass error ≤1e-4 | Additional momentum checks accounting for external impulses |
| Delivery | Both GPUs run; all simulation passes timed; no Vulkan validation errors; one-command build | 262,144-particle scaling case where memory permits |

Normalize position by domain length; fix relative-error denominator floors and checkpoints in W1. Validate each formulation against its own CPU reference. Compare kernels against a refined reference and deformation observables; do not expect identical trajectories. Report missed targets.

## 5 Design

```mermaid
flowchart TD
    A["Clear grid and bin counters"] --> B["Evaluate stress and build bins"]
    B --> C{"Selected transfer path"}
    C --> D["Linked serial gather"]
    C --> E["Prefix scan and fill index ranges"]
    E --> F["Contiguous serial or cooperative gather"]
    D --> G["Grid normalization forces and boundaries"]
    F --> G
    G --> H["Grid to particle and state update"]
    H --> I["Optional statistics reduction and next decision"]
    I --> J["Particle rendering and presentation"]
```

Timestamp the compact-kernel dual-grid operations, scan levels, and reduction passes separately.

**GPU resources:** particle position, velocity, deformation and affine matrices; grid mass and momentum; bin heads/links or counts/offsets/indices; reduction scratch; selector statistics; timestamp query and readback buffers. Buffers are allocated before timing. Compute write/read barriers separate dependent passes; a compute-to-graphics barrier protects particle rendering. Validation and synchronization validation remain enabled during development.

**Features and fallback:** require Vulkan 1.3, storage buffers, compute, and a timestamp-capable queue for the measured deliverable. Use synchronization2 and workgroup shared-memory reductions; neither floating-point atomics nor subgroup extensions are required for the gather paths. If optional subgroup acceleration is unavailable, use the shared-memory kernel. Check timestamp support and queue selection in W1; wall timing is a debugging fallback, not a replacement for the course’s per-pass timing requirement.

## 6 Evaluation

**Baselines:** linked serial quadratic gather; contiguous serial gather; fixed cooperative widths from a bounded development sweep; and the fixed CK-MPM comparator. The selector uses particle count and occupied-bin statistics, with thresholds trained on development scenes and frozen for held-out tests. Initialization-only selection is mandatory; online switching is optional. A CPU reference checks correctness rather than serving as the principal GPU speed baseline.

**Scenes and scale:** uniform, compact, separated-cluster, elastic beam, and impact scenes; start with 16,384 particles on 32³, then selected cases at 65,536 particles on 64³. Larger cases are optional. Use identical shared-core cases on both GPUs. Synthetic layouts isolate scheduling; physical scenes use consistent density and reference volume.

**Metrics:** completed ms/step, GPU ms per pass, simulation/rendering ms per frame separately, memory use, selector overhead, numerical errors, and failure cases. Run ten randomized paired blocks across two sessions, with warm-up and measured blocks of at least two seconds where practical. Report paired ratios and uncertainty; never add overlapping CPU preparation and GPU time. Compare methods within each device and record both host systems, GPU/driver, RTX power setting, and VRAM.

**Ablations:** (1) serial versus cooperative gathering with identical contiguous indices; (2) fixed versus selected strategy including decision overhead; (3) quadratic versus compact kernel under matched physical conditions, with accuracy reported. These separate execution improvements from numerical-method changes.

## 7 Risks and Plan B

Index construction or selection may cost more than cooperation saves. If so, retain the best validated fixed strategy and report the crossover or negative result. Device-specific behavior will be reported rather than hidden in one pooled average. Numerical failures trigger saved-state replay and reference checks, not relaxed tolerances.

Keep the CK-MPM reproduction limited to explicit elasticity and simple scenes. Use the authors’ implementation as a cross-check where compatible; do not substitute an unverified approximation and call it CK-MPM. If reproduction is blocked, resolve a reduced, instructor-approved anchor scope at the W3 checkpoint. Online switching, larger scenes, and visual polish are reduced before core validation, the research-anchor component, or reproducibility.

## 8 AI use and ethics

Log AI assistance in research, coding, testing, and writing, including human corrections and validation. Members must explain submitted code. Verify primary sources and retain unsuccessful runs.

Use procedural scenes, record asset/code licenses, and preserve attribution. Publish revisions and patches. Do not claim novelty or published-method speedups without supporting comparisons.

## 9 Weekly plan by member

| Week | A GPU core | B Algorithm | C Evaluation | D Demo and delivery |
| --- | --- | --- | --- | --- |
| W1 | Device checks, buffers, Vulkan skeleton | Equation specification and transfer design | CPU tests, error definitions, anchor audit | Build script, procedural scenes, repository setup |
| W2 | Linked path, barriers, timestamps | Cooperative gather and CK core | Contribution checks, CPU/GPU comparisons | Viewer and identical scene inputs |
| W3 | Optimize measured bottlenecks, capture | Complete fixed paths, initial selector | First pass timings, CK qualification | Five-minute midpoint demo and figures |
| W4 | Cross-device fixes and overhead reduction | Freeze rule; optional online switching | Held-out experiments and ablations | Video draft, project page, reproduction checks |
| W5 | Validation clean-up and release tag | Method documentation and limitations | Final tables, failures, report verification | Video, page, presentation and packaging |

**Checkpoints:** D1 at the end of W1: proposal and runnable Vulkan skeleton. D2 at the end of W3: GPU core, five-minute demo, RenderDoc capture, and first per-pass timing table. W5 final: one-command source build with README and v1.0 tag; 4–6 page ACM acmart report; 60–90 second video plus 30-second cut; one-page project website; 10-minute presentation and 5-minute Q&A; peer evaluation. Include the AI-use log and license/ethics statement with the final package.
