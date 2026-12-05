# MPM equations as implemented (Q and CK)

The contract that the GPU passes (lane B) and the CPU reference (lane C) are both
written from. If code and this file disagree, one of them is a bug; fix it
or change this file in the same PR.

Sources:
- Paper: Liu, Wang, Li, *CK-MPM: A Compact-Kernel Material Point Method*, ACM
  TOG 44(4), 2025, doi:10.1145/3731155 (preprint arXiv:2412.10399).
- Authors' code: github.com/Simulation-Intelligence/CK-MPM, Apache-2.0, read at
  commit `548f76651e5317e1dea692677eefcacc9d2dea92`. Cited below as
  `kernel:` = `include/mpm_kernel.cuh`, `algo:` = `include/mpm_algorithm.cuh`,
  `py:` = `python-src/python_demo.py`.
- Quadratic MLS-MPM: Hu et al., *A Moving Least Squares Material Point Method*,
  ACM TOG 37(4), 2018.

Notation: `x_p, v_p, F_p, C_p` particle position, velocity, deformation
gradient, affine velocity matrix; `m_i, (mv)_i, v_i` node mass, momentum,
velocity; `w_ip` weight of node i for particle p; `d_ip = x_i − x_p`.

## 1. Units and parameters

SI units throughout. Defaults (`SimParams`, `src/sim/sim_params.hpp`):

| Symbol | Meaning | Default |
|---|---|---|
| `L` | domain edge (cube `[0, L]³`) | 1 m |
| `n` | cells per axis | 32 |
| `dx = L/n`, `inv_dx = 1/dx` | cell size | 1/32 m |
| `ppc` | particles per cell at creation | 8 |
| `E`, `ν` | Young's modulus, Poisson ratio | 1e5 Pa, 0.3 |
| `ρ` | density | 1000 kg/m³ |
| `g` | gravity | (0, −9.81, 0) m/s² |

Derived:
- `μ = E / (2(1+ν))`, `λ = Eν / ((1+ν)(1−2ν))` (Lamé; py:22-23).
- `V_p0 = dx³/ppc`, `m_p = ρ·V_p0`, the same for every particle (py:12-13 use
  the same rule with ppc = 8).

## 2. Time step

`dt = cfl · dx / c`, `c = sqrt((λ + 2μ)/ρ)` (p-wave speed; py:55-56 writes the
same expression as `E(1−ν)/((1+ν)(1−2ν)ρ)`). The same dt is used for Q and
CK in every comparison (spec §5).

Default `cfl = 0.3` (resolved by lane B). On the 32³ `block` drop (2000 steps;
also 4000 steps at `cfl = 0.05` so the block reaches floor impact, plus 2000
steps on the pinned `block` with `pin_x = 0.5`), both Q and CK remained finite
with `det F > 0` and zero `J ≤ 0` events across `cfl ∈ {0.05, 0.1, 0.2, 0.3,
0.4}` (2000-step envelope minimum `det F` at `0.4`: `0.7216` for Q, `0.4418` for
CK; at `0.3`: `0.7396` for Q, `0.5015` for CK). Keeping `cfl = 0.3` leaves
stability margin below `0.4` while keeping the same `dt` for both kernels.

## 3. Quadratic B-spline (Q): one grid, 27 nodes

Node i sits at `x_i = i·dx` (grid offset 0).

- Base node: `b = floor(x_p·inv_dx − 0.5)` per axis; local `u = x_p·inv_dx − b`
  (`u ∈ [0.5, 1.5)`).
- 1D weights for nodes `b, b+1, b+2`:
  `N0 = 0.5(1.5 − u)²`, `N1 = 0.75 − (u − 1)²`, `N2 = 0.5(u − 0.5)²`
  (py:134).
- 3D weight: product over axes; 27 nodes.
- MLS inertia: `D_p = Σ_i w_ip d_ip d_ipᵀ = (dx²/4)·I` (constant), so
  `D_p⁻¹ = 4·inv_dx²·I` (Hu et al. 2018).

## 4. Compact kernel (CK): two staggered grids, 2×8 nodes

1D kernel (kernel:39-44, py:65-66):

`K1(r) = 1 − |r| + sin(2π|r|)/(2π)` for `|r| < 1`, else 0.
`K1′(r) = sign(r)·(cos(2π|r|) − 1)` (kernel:72-75).

Checks (lane B's unit tests): `K1(0) = 1`, `K1(1) = 0`,
`K1(u) + K1(1−u) = 1` for `u ∈ [0,1]` (the sines cancel), `K1′(0) = K1′(1) = 0`,
`K1″` continuous (C²). `max|K1′| = 2` at `|r| = 0.5`.

Grids: `g = −` and `g = +` with sign `s_g = −1, +1`. Index mapping: in
this code grid index 0 is `+` (offset +1/4) and 1 is `−`
(`make_uniforms`, `grid_offset[g]`); in the authors' code
`consecutiveGridIndex` 0 is `−`. The order never matters for the maths;
mind it only when comparing per-grid data with theirs. Node i of grid g sits at
`x_i = (i + s_g/4)·dx` (algo:1722: `xi = (d + gridIndex·0.25)·dx`).

Per particle and grid:
- Base node: `b_g = floor(x_p·inv_dx − s_g/4)` per axis (algo:64-66; the
  authors truncate with a cast, which equals floor for positive coordinates).
- Local `u = x_p·inv_dx − (b_g + s_g/4)`, `u ∈ [0, 1)`.
- 1D weights for nodes `b_g` and `b_g+1`: `K1(u)` and `1 − K1(u)` (algo:1727-1735,
  kernel:110; `1 − K1(u) = K1(1−u)`).
- 3D weight: product over axes; 8 nodes per grid. On each grid the weights
  sum to 1, so each grid receives the particle's **full** mass and momentum.
- MLS inertia, summed over **both** grids (16 nodes):
  `D_p = Σ_g Σ_i w_ip d_ip d_ipᵀ` (algo:1737, 1612). It is **not** constant
  (K1 does not reproduce linear functions on one grid), so it is computed and
  inverted per particle as a full 3×3 matrix.
- Averaging: each grid alone is a full representation; G2P averages the two
  (factor 0.5 on v, algo:1629/1645). Equivalently every one of the 16 nodes
  has weight `w_ip/2`, and the "half" inertia is `D̂_p = 0.5·D_p` (algo:1740).

## 5. Material: compressible neo-Hookean

Energy `Ψ(F) = μ/2 (tr(FᵀF) − 3) − μ ln J + λ/2 (ln J)²`, `J = det F`.

- First Piola–Kirchhoff: `P = μ(F − F⁻ᵀ) + λ ln J · F⁻ᵀ`.
- Kirchhoff stress used in the transfer: `τ = P Fᵀ = μ(FFᵀ − I) + λ ln J · I`
  (no inverse, no SVD).

Deviation: the authors' elastic examples use fixed-corotated (py:85-91,
material `kFixedCorotated`), which needs an SVD per particle. The spec
(§2) fixes neo-Hookean for this project; both kernels use the same material,
so the Q-vs-CK comparison is unaffected. Report this in the method write-up.

## 6. One substep

### 6.1 Clear
All `m_i = 0`, `(mv)_i = 0` on every grid.

### 6.2 Material (per particle)
`τ_p = μ(F_p F_pᵀ − I) + λ ln J_p · I`.
If `J_p ≤ 0` the particle is invalid: count it (validity check, spec §8) and
do not take `ln` of it.

### 6.3 P2G (MLS / APIC, per particle → nodes)
Affine momentum matrix:
- Q: `A_p = m_p C_p − dt·V_p0·(4·inv_dx²)·τ_p`.
- CK: `A_p = m_p C_p − dt·V_p0·τ_p·D̂_p⁻¹` with `D̂_p = 0.5·D_p` from §4,
  evaluated at the particle's current position (algo:1740).
  **Multiplication order.** MLS gives `∇w_ip ≈ w_ip·D̂_p⁻¹·d_ip`, so the
  stress term of node i's momentum is `−dt·V_p0·w_ip·τ_p·D̂_p⁻¹·d_ip`: τ on
  the left. The authors compute `D̂⁻¹·τ` instead
  (`D.MatrixMultiplication(contribution)`, algo:1744). τ and D̂ are both
  symmetric, so the two orders are transposes of each other and differ
  whenever D̂ is not a multiple of I, which for CK it is not (off-diagonals
  up to 23 %, §9). For Q, `D⁻¹ = 4·inv_dx²·I` and the order is irrelevant.
  We use the derived order `τ·D̂⁻¹` (confirmed by lane B): from the MLS gradient
  `∇w̃_ip = ŵ_ip D̂_p⁻¹ d_ip` (Hu et al. 2018), the variational nodal force is
  `f_ip = −V_p0 τ_p ∇w̃_ip = −V_p0 ŵ_ip (τ_p D̂_p⁻¹) d_ip`. Moreover, exact
  internal torque balance `Σ_i d_ip × f_ip = 0` requires `Σ_i f_ip d_ipᵀ =
  −V_p0 M D̂_p` to be symmetric; `M = τ_p D̂_p⁻¹` yields `−V_p0 τ_p` (symmetric),
  whereas `M = D̂_p⁻¹ τ_p` yields `−V_p0 D̂_p⁻¹ τ_p D̂_p` (not symmetric in
  general). Lane C's CPU reference has a unit test with a non-diagonal `D̂` so
  the GPU and CPU cannot silently disagree.

  **FP32 inertia scaling (GPU):** to avoid `dx⁶` underflow when inverting a
  3×3 matrix in FP32 at fine grids, `material.comp` and `g2p.comp` form the
  dimensionless `D_norm = D_p / dx²` using `r_ip = d_ip / dx` (condition number
  ≤ 1.9, `det(D_norm) ~ O(1)`) and rescale `D̂⁻¹ = 2·inv_dx² · D_norm⁻¹` in P2G
  and `C_p = inv_dx · B_norm D_norm⁻¹` in G2P.

For each node i the particle touches (27 for Q; 8 on each CK grid):
- `m_i += w_ip m_p`
- `(mv)_i += w_ip (m_p v_p + A_p d_ip)` (algo:1784)

Lane B's strategies (G-link, G-coop, S-atom) change how these sums are
gathered, never the sums themselves.

### 6.4 Grid update (per node, on every grid)
1. If `m_i > 1e-8·m_p` (py:151): `v_i = (mv)_i/m_i`, else `v_i = 0`.
2. `v_i += dt·g` (py:154).
3. Slip walls: for each axis a, if `x_i[a] <= wall_lo` and `v_i[a] < 0`, set
   `v_i[a] = 0`; if `x_i[a] >= wall_hi` and `v_i[a] > 0`, set `v_i[a] = 0`.
   `wall_lo = 3·dx`, `wall_hi = L − 3·dx`; `x_i` includes the CK grid offset,
   so both CK grids see the same planes. Both GPU and CPU implement the
   inclusive test with a `1e-4·dx` tolerance (`x_i[a] <= wall_lo + 1e-4·dx`,
   `x_i[a] >= wall_hi − 1e-4·dx`) so FP32 and FP64 constrain the exact same
   boundary-plane nodes for non-power-of-two `cells` (every non-boundary node
   is at least `0.25·dx` away).
   Why inclusive (`<=` / `>=` rather than strict `<` / `>`): for Q, node
   `j = 3` sits directly on `wall_lo` (and `j = n − 3` on `wall_hi`). Under a
   strict inequality that boundary node stayed unconstrained, leaving 87.5 % of
   a particle's Q velocity weight unconstrained at `wall_lo` (and triggering
   ~175,000 G2P clamps over a 2,000-step drop when the clamp sat at `wall_lo`).
   Including the plane constrains nodes `0..3` and `(n−3)..n` symmetrically for
   Q; CK has no nodes on integer multiples of `dx`, so its constrained set is
   unchanged.
   Deviation: the authors zero the whole velocity in a band of 8 cells
   (sticky, py:157-162). The spec (§5) asks for slip walls.
4. Pinned nodes (cantilever): `v_i = 0` for nodes with `x_i[0] < x_pin`.
Store `v_i` in place of `(mv)_i` (the authors do the same, py:158).

### 6.5 G2P (nodes → particle)
- Q: `v_p = Σ_i w_ip v_i`, `B_p = Σ_i w_ip v_i d_ipᵀ`,
  `C_p = 4·inv_dx²·B_p`.
- CK (algo:1565-1650): over both grids, 16 nodes:
  `v_p = 0.5·Σ_g Σ_i w_ip v_i`, `B_p = Σ_g Σ_i w_ip v_i d_ipᵀ`,
  `D_p = Σ_g Σ_i w_ip d_ip d_ipᵀ` (at the pre-advection position),
  `C_p = B_p D_p⁻¹` (the two 0.5 factors cancel).
- Both: `F_p ← (I + dt·C_p) F_p` (algo:131-152), `x_p ← x_p + dt·v_p`.
- Clamp `x_p` into the far-away domain safety bound `[dx, L − dx]` per axis as
  a numerical safety net (also zeroing `v_p[a]`), written as `!(x >= lo)` /
  `!(x <= hi)` so a NaN position is clamped too, and count clamped particles
  once per particle (GPU `counters[1]`, CPU `last_clamp_count()`).
  Why `[dx, L − dx]` rather than `[wall_lo, wall_hi]`: in standard MLS-MPM and
  the authors' CK-MPM code, contact is enforced on the grid, not by clamping
  particles at `wall_lo`. Because a grid slip wall decelerates particles
  smoothly over a ~0.5·dx transition band (e.g. CK particles dip ~0.03–0.15·dx
  below `3·dx` during impact before rebounding), placing the particle clamp at
  `wall_lo` creates a second, non-variational particle-level wall on top of the
  grid wall. Placing the safety net at `[dx, L − dx]` keeps it 2·dx clear of
  the slip walls (zero clamps during normal block drops for both Q and CK)
  while still 0.5·dx inside the valid stencil domain `[0.5·dx, L − 0.5·dx]`.
  All grid indexing also goes through `clamp_base_node` / `node_index` in
  `shaders/shared/sim_shared.h`, so no particle can index outside the grid.

## 7. Validity checks (spec §8)
- No NaN/Inf in `x, v, F, C`.
- `det F_p > 0` for every particle.
- Relative mass error: `|Σ_i m_i − N m_p| / (N m_p) ≤ 1e-4` per grid after P2G
  (each CK grid must hold the full mass).

## 8. Differences from the authors' code
| Item | Authors | Here | Why |
|---|---|---|---|
| Material | fixed-corotated (SVD) | neo-Hookean | spec §2; same for both kernels |
| Walls | sticky band of 8 cells | slip planes at 3 cells | spec §5 |
| Python demo transfer | PIC with kernel gradients | MLS/APIC as in their CUDA code | spec §2 asks for APIC |
| CK P2G stress term | `D̂⁻¹·τ` (algo:1744) | `τ·D̂⁻¹` | derived MLS order and exact torque symmetry; see §6.3 |
| G2P2G fusion, sparse grid, CUDA atomics | yes | no (dense grid, separate passes; S-atom only on RTX) | spec non-goals |
| dt | adaptive, 0.05·dx/c and velocity CFL | fixed, `cfl·dx/c` | matched dt for Q vs CK; see §2 |

**Run-level check against the authors' Python demo**
(`docs/results/2026-12-05-authors-crosscheck/`, test
`tests/test_authors_crosscheck.cpp`): one substep from F = I, C = 0 (zero
stress, no affine term, so the material and APIC rows above do not apply)
gives the same positions and velocities as `python-src/python_demo.py` run in
float64, for CK and Q: kernel weights, CK grid offsets, the two-grid average
and gravity match. F differs by 6-11 % of the F update, from the F-update
formula (their exact kernel gradient vs our `B·D⁻¹`).

## 9. Open questions
1. **Resolved (lane B):** stable `cfl` for both kernels (§2) — `0.3` kept as
   default (`cfl ∈ {0.05, 0.1, 0.2, 0.3, 0.4}` all stable; `0.3` leaves margin
   below `0.4`).
2. Is CK's `D_p` safe to invert in float? A quick NumPy check (2,000 random
   positions, units of dx) gave `cond(D_p) ≤ 1.9` and off-diagonal terms up to
   23 % of the smallest diagonal entry: well conditioned, but genuinely not
   diagonal, so the full 3×3 inverse is required (scaled via dimensionless
   `D_norm` in FP32). Lane C repeats this in the CPU reference tests (sweep
   positions, assert `cond < 10`).
3. **Resolved (lane B):** CK P2G multiplication order `τ·D̂⁻¹` vs `D̂⁻¹·τ`
   (§6.3) — kept `τ·D̂⁻¹` by MLS gradient derivation and exact angular-momentum
   symmetry.
4. The paper's exact claim for CK vs quadratic diffusion uses its own scenes;
   ours (beam, jelly) are smaller. Note this when comparing.
