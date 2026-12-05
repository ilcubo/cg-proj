# CPU Reference and Snapshot Validation Tools

Double-precision (`double`) single-thread CPU MPM reference (`CpuReference`) for
both kernels (`Kernel::Quadratic` and `Kernel::Compact`), energy metrics, and
Python `.ckps` v2 validation tools. Written directly from
[`mpm-equations.md`](mpm-equations.md).

## 1. What `CpuReference` computes

Files: `src/sim/cpu_reference.hpp`, `src/sim/cpu_reference.cpp`.

`CpuReference(const SimParams& params)` derives grid and material constants via
`derive(params)` and pre-allocates its grid workspace
(`num_grids * nodes_per_grid` entries of `(velocity_xyz / momentum_xyz, mass)`).

Per substep (`step(ParticleState& state)`):

1. **Clear grid** (`grid_` zeroed) and reset `last_clamp_count()`,
   `last_invalid_J_count()`.
2. **Material + P2G**:
   - Compressible neo-Hookean Kirchhoff stress
     `tau = mu * (F F^T - I) + lambda * ln(J) * I`. If `J <= 0` or non-finite,
     `tau` is zeroed and `last_invalid_J_count()` increments without taking
     `ln(J)`.
   - **Q** (`Kernel::Quadratic`): 1 grid (offset `0`), 27 nodes per particle,
     quadratic B-spline weights, `A_p = m_p C_p - dt * V_p0 * (4 * inv_dx^2) * tau`.
   - **CK** (`Kernel::Compact`): 2 staggered grids (grid 0 at `+dx/4`, grid 1 at
     `-dx/4`), 8 nodes per grid per particle, 1D kernel
     `K1(r) = 1 - |r| + sin(2*pi*|r|)/(2*pi)` (`|r| < 1`), full 3x3 inertia
     `D_p = sum_g sum_i w_ip d_ip d_ip^T`, `D_hat = 0.5 * D_p`,
     `A_p = m_p C_p - dt * V_p0 * (tau * inv(D_hat))`.
3. **Grid update** (each grid `g`):
   - Nodes with `m_i > 1e-8 * m_p`: normalize `v_i = (mv)_i / m_i`, add
     `dt * g`, apply inclusive slip walls at `derived.wall_lo` and
     `derived.wall_hi` (`<= wall_lo + 1e-4 * dx`, `>= wall_hi - 1e-4 * dx`,
     zeroing inward normal velocity component), and apply `params.pin_x`
     (`v_i = 0` if `x_node.x < *pin_x`).
   - Empty/sub-threshold nodes keep zero velocity.
4. **G2P, `F` update, advection**:
   - **Q**: `v_p = sum w_ip v_i`, `B_p = sum w_ip v_i d_ip^T`, `C_p = 4 * inv_dx^2 * B_p`.
   - **CK**: over all 16 nodes across both grids, `v_p = 0.5 * sum w_ip v_i`,
     `B_p = sum w_ip v_i d_ip^T`, `D_p = sum w_ip d_ip d_ip^T`,
     `C_p = B_p * inv(D_p)`.
   - `F_p <- (I + dt * C_p) * F_p`, `x_p <- x_p + dt * v_p`, far-away
     safety-net clamp to `[dx, L - dx]` (zeroing the clamped velocity component
     and counting once per clamped particle in `last_clamp_count()`),
     `step += 1`, `time += dt`.

Public API:

```cpp
class CpuReference {
 public:
  explicit CpuReference(const SimParams& params);
  void step(ParticleState& state);
  void run(ParticleState& state, uint32_t n);
  [[nodiscard]] const SimParams& params() const;
  [[nodiscard]] const Derived& derived() const;
  [[nodiscard]] std::span<const glm::dvec4> grid() const;
  [[nodiscard]] uint64_t last_clamp_count() const;
  [[nodiscard]] uint64_t last_invalid_J_count() const;
};
```

## 2. Readings and Decisions from `mpm-equations.md`

- **Grid mass threshold (`m_i > 1e-8 * m_p`) wraps the entire node update**:
  normalize, gravity, slip walls, and pin run only when `m_i > 1e-8 * m_p`;
  other nodes stay at zero velocity (matching `py:151-158`).
- **CK cubic tail vs `1e-8 * m_p` threshold (numerical note)**: `1 - K1(u) = O(u^3)`
  near `u = 0`. Because `make_block` places particles at `(i + 0.25) dx` and
  `(i + 0.75) dx` (`u = 0` on CK grid 0 and grid 1 respectively), moving
  particles off `u = 0` by a tiny step puts outer edge/corner weights below
  `1e-8`. On an unshifted 20-step uniform-translation or random-velocity block
  test, zeroing those sub-threshold boundary nodes produces a `~1.39e-9` relative
  momentum change and `~1.38e-8` `C` perturbation; shifting initial coordinates
  by `+0.125 * dx` avoids `u = 0` and recovers exact (`< 1e-12`) conservation.
- **Slip-wall inequalities and safety clamp (§6.4–6.5)**: inclusive
  `x_node[a] <= wall_lo + 1e-4 * dx` with `v[a] < 0`, and
  `x_node[a] >= wall_hi - 1e-4 * dx` with `v[a] > 0` (matching the GPU's FP32
  check on non-power-of-two `cells`). The G2P safety clamp sits at `[dx, L - dx]`
  (2·dx outside the slip walls, so normal contact triggers zero clamps), zeroes
  `v_new[a]` on any clamped axis (fixing an earlier omission vs §6.5 and
  `g2p.comp`), and increments `last_clamp_count()` once per clamped particle.
- **CK linear reproduction**: holds across the two staggered grids combined
  (`0.5 * sum_g sum_i w_ip * d_ip = 0`), not on a single grid individually (where
  the residual is `-dx / (2*pi) * sin(2*pi*u_g)` per axis).
- **CK P2G stress multiplication order**: `tau * inv(D_hat)` per §6.3, verified
  explicitly with a non-diagonal `D_hat` and anisotropic `F` in unit tests so
  GPU and CPU cannot silently disagree.
- **Invalid `J <= 0` handling**: skips `ln(J)`, sets `tau = 0`, increments
  `last_invalid_J_count()`, and leaves `F` intact for `check_validity`.
- **Discrete free-fall position**: symplectic Euler velocity-before-advection
  gives `x(t) = x0 + v0 * t + 0.5 * g * t * (t + dt)`.
- **Mechanical energies (`src/sim/metrics.{hpp,cpp}`)**:
  `Energies { kinetic, elastic, gravitational, total }` where `elastic` sums
  compressible neo-Hookean `Psi(F) * V_p0` and `gravitational` sums
  `-m_p * dot(g, x_p)` (`+m_p * |g| * y` relative to `y = 0` for default `g`).

## 3. How to Run

Unit tests (CPU only, no GPU required):

```bash
make test
./build/debug/ckmpm_tests -tc="*cpu_reference*,*energies*"
```

Python snapshot tools (Python 3 + NumPy only):

```bash
python3 scripts/test_ckps.py
python3 scripts/compare_snapshots.py test.ckps ref.ckps
```

`scripts/ckps.py` exposes `load(path) -> dict(x, v, F, C, step, time, kernel, cells, ppc, domain, dt)`
for format v2 `.ckps` files (column-major `F` and `C` transposed to row-major
`(n, 3, 3)` float64 arrays). `scripts/compare_snapshots.py` rejects mismatched
configurations (`kernel`, `cells`, `ppc`, `domain`, `dt`, particle count; exit 2),
prints spec §8 metrics (`pos_rmse_norm`, `vel_rel_l2` with `|g| * dt` floor,
`F_rel_fro`, `min_det_F`, `finite`), and exits 1 if out of tolerance.

## 4. Test List

In `tests/test_cpu_reference.cpp` and `tests/test_metrics.cpp`:

1. `cpu_reference: weights partition of unity and linear reproduction`: Q (27
   nodes) and CK (8 nodes per grid, 500 random points) weights, single-grid CK
   moment residual, and two-grid linear cancellation.
2. `cpu_reference: CK D_hat_p conditioning over >= 2000 positions`: 2,500 random
   points; `cond(D_hat) < 10` (measured max `1.9188`) and max off-diagonal ratio
   `> 0.1` (measured `0.2347`).
3. `cpu_reference: CK P2G uses tau * inv(D_hat) order`: single particle with
   non-diagonal `D_hat` and anisotropic `F` matches `tau * inv(D_hat)` on grid
   velocities to `< 1e-12` and differs from `inv(D_hat) * tau`.
4. `cpu_reference: P2G grid mass sum equals particle mass sum`: both kernels,
   per-grid mass sum matches `N * m_p` to `< 1e-12` relative.
5. `cpu_reference: rest stays at rest`: both kernels, 50 steps, `gravity = 0`,
   `F = I`, `v = 0` stays unchanged to `< 1e-12`.
6. `cpu_reference: free fall matches analytic trajectory`: both kernels, 20
   steps under gravity match `v = g * t` and `dx = 0.5 * g * t * (t + dt)` to
   `< 1e-9` relative; `F = I`, `C = 0`.
7. `cpu_reference: uniform translation without gravity`: both kernels, 20 steps
   with constant `v0` match exact translation and momentum to `< 1e-12`; `C = 0`.
8. `cpu_reference: momentum conservation without gravity or walls`: both kernels,
   random small initial velocities, momentum conserved to `< 1e-10` over 20
   steps.
9. `cpu_reference: elastic recovery`: both kernels, `F = diag(1.05, 1, 1)`, 200
   steps; elastic energy drops initially, kinetic rises, `det F > 0`, finite.
10. `cpu_reference: block drop to floor with walls`: both kernels, `make_scene`
    `"block"` (`cells = 15`, 512 particles), 400 steps; finite, `min det F > 0`,
    mass conserved to `< 1e-10`, zero safety clamps, all particles inside
    `[wall_lo - dx, wall_hi + dx]`.
11. `cpu_reference: slip walls constrain nodes on wall_lo and wall_hi`: Q on
    `cells = 15`, checks that boundary-plane nodes `j = 3` and `j = 12` obey
    the slip-wall velocity constraint.
12. `cpu_reference: G2P safety clamp uses [dx, L-dx], zeroes velocity, and counts once per particle`:
    both kernels, NaN and out-of-bounds particles clamp to `[dx, L - dx]`, zero
    the clamped velocity components, and count once per particle.
13. `cpu_reference: pinned region stays at rest under gravity`: both kernels,
    `pin_x = 0.5`, pinned block stays at rest (`< 1e-12`), unpinned block falls.
14. `energies: kinetic, elastic, gravitational, and total`: empty state, rest at
    `F = I`, known `v` and diagonal `F`, zero gravity, mismatched size throw.

## 5. Performance (100 steps, default `block` scene)

Measured on Intel Core i7-1165G7 @ 2.80 GHz (single thread, Linux 7.3.6, GCC
16.2.1), `make_scene(SimParams{}, "block")` (`cells = 32`, `ppc = 8`, `N = 6480`
particles, 100 steps):

| Build | Kernel | Total (ms) | ms/step |
|---|---|---|---|
| Debug (`-O0`) | Q | 15801.658 | 158.0166 |
| Debug (`-O0`) | CK | 16121.184 | 161.2118 |
| Release (`-O3`) | Q | 541.906 | 5.4191 |
| Release (`-O3`) | CK | 1150.839 | 11.5084 |
