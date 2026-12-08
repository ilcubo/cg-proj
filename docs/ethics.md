# Ethics and Responsibility Statement

This document accompanies the **ckmpm** 3D Vulkan Material Point Method (MPM) term project (2110479 Computer Graphics), a reduced reproduction of **CK-MPM** (Liu, Wang, Li, *CK-MPM: A Compact-Kernel Material Point Method*, ACM TOG 44(4), SIGGRAPH 2025, `doi:10.1145/3731155`) compared against quadratic B-spline MLS-MPM (Hu et al., ACM TOG 37(4), 2018).

## 1. AI Assistance and Human Verification

AI coding and writing tools assisted across project design, Vulkan compute and viewer code, double-precision CPU reference implementation, benchmark and accuracy analysis scripts, claims-ledger auditing, and technical report drafting. Every AI-assisted contribution is recorded chronologically with its tool and verification status in [`docs/ai-use-log.md`](ai-use-log.md).

All AI-generated code and text were reviewed and gated by human team members and automated checks:
- **Mathematical and code checks:** CK-MPM weights, staggered-grid offsets, dimensionless inertia normalization (`D_norm`), and stress multiplication order (`tau * inv(D_hat)`) were audited against the paper and the authors' reference code, and cross-checked with unit tests and a one-step float64 Python/Taichi comparison.
- **Correctness and validation checks:** GPU simulations were checked against the single-thread FP64 `CpuReference` (`--check-every`), headless RenderDoc command captures, and Khronos Vulkan validation with synchronization validation (including `syncval_shader_accesses_heuristic`).
- **Bugs caught and corrected:** Human review and testing uncovered and fixed concrete AI-generated errors, including missing velocity zeroing and clamp counting in `CpuReference`, strict rather than inclusive slip-wall inequalities on quadratic boundary nodes, missing warm-up probing in the initial strategy selector, and SPIR-V `LocalSizeId` rejections on older validation layers.
- **Claims discipline:** Numerical claims in deliverables trace back to [`deliverables/claims.md`](../deliverables/claims.md), which was independently verified against raw JSON/CSV logs under `docs/results/`.
- **Team accountability:** Every entry in the AI-use log was reviewed and approved by Jeerabhat on 2026-12-08, and each team member is responsible for being able to explain the submitted code.

## 2. Third-Party Software, Fonts, and Attribution

Every third-party library and font bundled, fetched, or consulted is inventoried with pinned versions and full license texts in [`THIRD_PARTY_LICENSES.md`](../THIRD_PARTY_LICENSES.md):

| Component | Version | License | Role |
|---|---|---|---|
| Vulkan-Headers | `vulkan-sdk-1.4.363.0` | MIT (chosen from Apache-2.0 OR MIT) | Vulkan API headers (shipped) |
| volk | `vulkan-sdk-1.4.363.0` | MIT | Runtime Vulkan loader (shipped) |
| Vulkan Memory Allocator (VMA) | `v3.5.0` | MIT | GPU memory allocation (shipped) |
| vk-bootstrap | `v1.4.363` | MIT | Vulkan instance/device/swapchain setup (shipped) |
| SDL3 | `release-3.4.22` | zlib | Windowing and input, statically linked (shipped) |
| GLM | `1.0.3` | MIT (chosen from MIT or Happy Bunny) | Vector and matrix math (shipped) |
| Dear ImGui | `v1.93.1` | MIT | Viewer UI, plus `imstb_*.h` public domain/MIT (shipped) |
| Roboto Medium | `2.001152` | Apache-2.0 | Embedded UI font via Dear ImGui (shipped) |
| RenderDoc in-app API header | `v1.46` | MIT | Vendored header for headless captures (shipped) |
| doctest | `v2.5.3` | MIT | Unit testing framework (build/test only, not shipped) |
| glslang | `vulkan-sdk-1.4.363.0` | BSD-3-Clause / BSD-2-Clause / MIT / Apache-2.0 | Fallback GLSL-to-SPIR-V compiler (build only, not shipped) |

Notes on attribution and licensing:
- **Anchor code attribution:** The authors' CK-MPM repository (`Simulation-Intelligence/CK-MPM`, Apache-2.0, consulted at commit `548f76651e5317e1dea692677eefcacc9d2dea92`) was read for equation verification and executed standalone during the one-step Python/Taichi cross-check; it is not vendored into this repository.
- **System graphics stack:** The system Vulkan loader and GPU drivers on user machines retain their respective vendor/system licenses.
- **Project license:** No licence has been chosen yet, so all rights are reserved. The team will decide on a licence after grading. Third-party components keep their own licences listed above.

## 3. Datasets, Assets, and Privacy

- **Procedural scenes only:** All simulation scenes (`block`, `jelly`, `cantilever`, `cantilever-small`, `uniform`, `clustered`, `jelly-wall`, `jelly-collide`) are generated deterministically in code (`src/sim/scene.cpp`). No external geometry datasets, game/film assets, texture packs, or human scans were used or redistributed.
- **Privacy and personal data:** Published benchmark logs, validation logs, and manifests contain no personal names, e-mail addresses, student IDs, or personal workstation paths (local directory paths and usernames were stripped or replaced with repository-relative paths). Course deliverables include only the course-required author names and student IDs.

## 4. Compute and Energy Footprint

Benchmarking and evaluation ran exclusively on two consumer laptops (one integrated Intel Iris Xe laptop and one discrete NVIDIA RTX 3050 Laptop), without datacenter GPUs or multi-node clusters. Following the paired protocol in `docs/results/README.md`, each timing run performed 5 randomized blocks with 32 warm-up substeps calibrated to at least 500 ms of GPU execution per run (`PROTO`), keeping compute time and energy consumption modest. No benchmarks or timing measurements were executed while a laptop was in power-saving mode, and exact wall-clock energy consumption in Wh was not instrumented (treated qualitatively here).

## 5. Reproducibility and Honest Reporting

- **Reproducible artifacts:** Dependencies are pinned by tag/version in `cmake/Dependencies.cmake`, builds require a single preset command, and every experiment under `docs/results/` records its commit hash, GPU/OS/driver metadata, CLI command, and raw timing/trace files.
- **Disclosure of negative and mixed results:** We report findings without cherry-picking, including cases where CK-MPM loses (`uniform` at 128^3 on RTX 3050 Laptop under G-link, `-2.7%`, `T-R-U128`), P2G strategies regress under low occupancy or atomic contention (`STRAT-R-U64`, `GAIN-R-U64-Q`, `GAIN-R-U64-CK`), the init-time selector systematically mis-predicts `block` at 32^3 CK (`SELECT-MISS`, `13.3%` slower), CK exhibits higher energy dissipation in impacts (`ENERGY-IMPACT-BLOCK`, `ENERGY-IMPACT-JELLY`), and 262,144-particle viewing fails to reach 30 fps outside clustered S-atom (`VIEW-R-LARGE`). Preliminary results recorded before physics fixes remain marked superseded and are excluded from claims.

## 6. Scope and Limits of Conclusions

All empirical conclusions are bounded to the two tested laptop configurations—one Intel Iris Xe (Linux `Mesa 26.3.1` ANV) and one NVIDIA RTX 3050 Laptop (Windows 11 `NVIDIA 610.91`), where Windows runs left desktop applications open while Linux runs used a text console. Performance ratios are compared strictly within each device and session rather than pooled into a cross-GPU average. Furthermore, because our reduced reproduction uses dense grids, explicit neo-Hookean elasticity, and separate non-fused passes rather than the anchor paper's sparse grids, SVD elasticity, and CUDA G2P2G fusion, our speedups and dissipation trends apply strictly to this reduced Vulkan formulation and should not be extrapolated as properties of the authors' full CUDA solver.
