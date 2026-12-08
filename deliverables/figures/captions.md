# Figure captions

> On laptop GPUs (Intel Iris Xe, RTX 3050 Laptop), how much simulation time does
> CK-MPM save over quadratic MLS-MPM at matched resolution, and what does it cost
> or gain in accuracy? Because the fastest particle-to-grid (P2G) strategy
> changes with scene, GPU and kernel, we also ask how close a selector that
> briefly times each strategy at start-up comes to the best fixed strategy, and
> how long a run must be to repay its cost.

The prefixes refer to row IDs in the [claims ledger](../claims.md). Q is blue
and CK is orange.

- **time-ratio** — Ratio of CK to Q median completed GPU time at matched
  resolution on Intel Iris Xe (Linux text console) and RTX 3050 Laptop
  (Windows, dedicated grid memory). Left: same strategy (G-link), where CK is
  faster in 15 of 16 cells (only RTX `uniform@128` is above 1.0 at 1.063×).
  Right: each kernel at its best plain strategy, where CK wins the small and
  clustered scenes (except Iris `clustered@128`) while Q overtakes CK on
  `uniform` scenes (32³–128³) and both 128³ grids on Iris Xe. Claims `PROTO`,
  `T-I-*`, `T-R-*`, `BEST-I-*`, `BEST-R-*`.
- **pass-breakdown** — Median GPU pass times for Q and CK with G-link at 64³
  on `uniform` and `clustered` on Intel Iris Xe (Linux text console) and
  RTX 3050 Laptop (Windows, dedicated grid memory). The percentages give the
  P2G median as a share of the sum of pass medians. CK grid timings aggregate
  both staggered grids. Claims `PASS-I-U64-*`, `PASS-I-C64-*`, `PASS-R-U64-*`,
  `PASS-R-C64-*`, `KERNEL`.
- **p2g-strategies** — Median completed GPU time per substep on Intel Iris Xe
  (Linux text console) and RTX 3050 Laptop (Windows, dedicated grid memory) for
  Q and CK across G-link, G-coop (W=32), S-atom (RTX only), S-atom-fx (merged),
  and S-atom-fx (direct). The time axis is logarithmic. Markers within each
  scene are offset vertically for legibility. Claims `PROTO`, `STRAT-*`,
  `WIDTH`, `ATOM`, `SATOMFX`.
- **cantilever-error** — Signed error in static tip deflection relative to
  the Timoshenko beam solution, measured on `cantilever-small` with G-link
  on Intel Iris Xe (Linux) across 32³, 64³ and 128³ grids. Deflection comes
  from the mean displacement over whole oscillation periods. Claims
  `ACC-REF`, `ACC-32`, `ACC-64`, `ACC-128`.
- **pipeline** — G-link Vulkan compute passes and storage buffers for Q and
  CK, followed by the viewer's position-buffer handoff. The order and
  compute barriers match the headless RenderDoc captures on Intel Iris Xe
  (Linux), `clustered` at 64³. The captures contain 80 Q and 128 CK
  dispatches over 16 substeps (or 80 CK dispatches with `--fuse-grids`), each
  preceded by a global compute memory barrier. The points draw follows the
  compute-to-vertex barrier in the viewer. Claims `PIPE`, `KERNEL`, `RDC-Q`,
  `RDC-CK`, `RDC-CK-FUSED`.
