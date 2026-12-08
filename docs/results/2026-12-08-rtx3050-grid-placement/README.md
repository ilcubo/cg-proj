# RTX 3050 Laptop (Windows): VMA grid-placement diagnosis and dedicated-grid fix

Root-cause diagnosis and before/after proof for the RTX 3050 memory-placement
slowdown (PR #51, [`docs/methods/gpu-memory.md`](../../methods/gpu-memory.md)).
Diagnosed by `pat21889` on the RTX 3050 laptop. Full write-up:
[`DIAG-SELECT.md`](DIAG-SELECT.md).

- **Date:** 2026-12-08
- **Commit:** base `9740540` (`feat/select-satomfx`) + temporary diagnostic
  hooks ([`diag-select/diag-hooks-and-fix.diff`](diag-select/diag-hooks-and-fix.diff));
  final clean fix landed in PR #51 (`1525257` on `dev`, NVIDIA-only dedicated
  `VkDeviceMemory` for `grid_`). The original patch file was omitted here (its
  changes are in PR #51).
- **GPU / driver:** NVIDIA GeForce RTX 3050 Laptop GPU (4 GB), NVIDIA 610.91
  (Vulkan 1.4.341), Windows 11, AC, power scheme `Turbo`, other apps closed.
- **Data:** [`DIAG-SELECT.md`](DIAG-SELECT.md), [`diag-select/`](diag-select/)
  (alternating runner `matrix.sh`, per-config JSON/logs, `clocks_*.csv`,
  `alloc_*.txt`, `vma_stats_*.txt`, `hashes_uniform64q.txt`, and summary tables
  `*table*.md`).

## Summary of findings

1. **Symptom:** `--strategy select` ran up to ~2× faster than a fixed run of the
   very same strategy (`uniform` 64^3 Q `satomfx` merged: 0.778 vs 1.489
   ms/substep).
2. **Ruled out:** different work (identical SHA-256 dump hashes across all 6
   runs: `2518d0fa06d0e1ad89b46378c00f97b3ccd9338c5d71514b66e927a15aafc68f`), GPU
   clock/warm-up (SM 1987–2025 MHz, P0 throughout; warm-up 32 → 5,000 substeps
   moved fixed time <= 3%), and buffer offset alignment (256 B / 64 KiB / 2 MiB
   all stayed ~1.498 ms).
3. **Block-size sweep (`diag-select/u64q_sweep/`):** placing the entire
   simulation in VMA block 0 at identical offsets showed a sharp step between
   48 MiB (1.500 ms/substep) and 64 MiB (0.805 ms/substep).
4. **Per-buffer isolation (`diag-select/u64q_perbuf/`):** moving only `grid_`
   to a dedicated `VkDeviceMemory` gave the entire speed-up (1.492 → 0.787 ms,
   0.528×); dedicating every buffer *except* `grid_` stayed slow (1.453 ms).
5. **Per-pass before/after (`uniform` 64^3 Q, `satomfx` merged, `diag-select/passes/`):**
   - `p2g`: **1.1020 → 0.4950 ms** (2.23× faster)
   - `g2p`: **0.2547 → 0.1491 ms** (1.71× faster)
   - `clear_grid` (0.0306 → 0.0306), `material` (0.0689 → 0.0693), and
     `grid_update` (0.0466 → 0.0466): unchanged.
6. **A/B across cases (5 alternating repeats on clean fix, `diag-select/final_tables.md`):**
   - `uniform` 64^3 Q: `select / fixed-same` **0.990** (was 0.512–0.535).
   - `clustered` 32^3 CK: `select / fixed-same` **1.005** (was 0.906–0.928).
   - Intel counter-check: Intel UHD unchanged (6.46 vs 6.46 ms), and Intel Iris
     Xe showed a 2–6% slowdown at 32^3 with a dedicated grid (PR #51), so PR #51
     applies the dedicated grid allocation on NVIDIA (`vendorID == 0x10DE`) only.
