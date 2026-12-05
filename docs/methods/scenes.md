# Procedural scenes

Code: `src/sim/scene.hpp`, `src/sim/scene.cpp`, `tests/test_scene.cpp`.

All scenes are deterministic and procedural (no external assets). Every particle
is placed on a regular lattice inside its cell, strictly inside the slip-wall
box `[wall_lo, wall_hi]^3` where `wall_lo = 3 * dx` and
`wall_hi = domain - 3 * dx` (`derive(params)`).

## API

- `scene_names()` returns the list of valid scene names in display order:
  `block`, `jelly`, `cantilever`, `cantilever-small`, `uniform`, `clustered`,
  `jelly-wall`, `jelly-collide`.
- `apply_scene_params(SimParams& params, std::string_view name)` sets
  scene-specific parameters (`pin_x`, `E`, `gravity`) and resets `pin_x` for
  unpinned scenes. Call before `derive(params)` and `make_scene(params, name)`.
- `make_scene(const SimParams& params, std::string_view name)` builds the
  initial `ParticleState`. Both functions throw `std::invalid_argument` listing
  all valid names on an unknown scene.

## Scene catalogue (default `domain = 1.0 m`, `ppc = 8`)

| Scene | Geometry (in units of `domain`) | `apply_scene_params` | `N` (`32^3`) | `N` (`64^3`) | Max p/cell | Initial `v` |
|---|---|---|---:|---:|---:|---|
| `block` | `[0.35, 0.65] x [0.5, 0.8] x [0.35, 0.65]` | clears `pin_x` | 6,480 | 57,760 | 8 | `(0, 0, 0)` |
| `jelly` | `[0.375, 0.625]^3` (cube, side `0.25 L`) | clears `pin_x` | 4,096 | 32,768 | 8 | `(0, -1, 0)` m/s |
| `cantilever` | `[0.125, 0.75] x [0.4375, 0.5625]^2` | `pin_x = 0.25 L` | 2,560 | 20,480 | 8 | `(0, 0, 0)` |
| `cantilever-small` | `[0.125, 0.75] x [0.4375, 0.5625]^2` | `pin_x = 0.25 L`, `E = 5e6 Pa` | 2,560 | 20,480 | 8 | `(0, 0, 0)` |
| `uniform` | full interior `[3, cells-3)^3`, strided | clears `pin_x` | 16,384 | 65,536 | 1 | `(0, 0, 0)` |
| `clustered` | 4 disjoint interior clumps | clears `pin_x` | 16,384 | 65,536 | 64 | `(0, 0, 0)` |
| `jelly-wall` | `jelly`'s cube | clears `pin_x`, `gravity = 0` | 4,096 | 32,768 | 8 | `(-2.5, 0, 0)` m/s |
| `jelly-collide` | `[0.125, 0.375] x [0.375, 0.625]^2` and its mirror `[0.625, 0.875] x ...` | clears `pin_x`, `gravity = 0` | 8,192 | 65,536 | 8 | `(+-2.5, 0, 0)` m/s (left cube `+`) |

### Impact pair (`jelly-wall`, `jelly-collide`)

Added to tell wall-condition effects from bulk effects (results:
`docs/results/2026-12-05-impact-wall-vs-mirror/`). Both run without gravity
and use the jelly drop's floor impact speed, `sqrt(1 + 2 * 9.81 * 0.28) = 2.55`
m/s, rounded to 2.5 m/s. `jelly-wall` sends the jelly cube into the `x = wall_lo`
slip wall. `jelly-collide` sends two cubes at each other; their lattices are
exact mirror images about `x = domain / 2` (tested), so by symmetry each cube
hits a frictionless plane at 2.5 m/s, the same continuum problem as
`jelly-wall` until maximum compression, but with no grid boundary condition
involved.

## Core sizes (`16,384` on `32^3`, `65,536` on `64^3`)

The scheduling probes (`uniform` and `clustered`) use the exact particle count
`N = 2 * cells^2 * ppc`. At the default `ppc = 8` this matches every core and
stretch size in the spec:

- `32^3`: `16,384` particles
- `64^3`: `65,536` particles
- `128^3`: `262,144` particles

**Why `jelly` does not hit `16,384` or `65,536`:** at `ppc = 8`, `16,384`
particles require `2,048 = 2^11` cells and `65,536` require `8,192 = 2^13`
cells. Neither `2^11` nor `2^13` is a perfect cube (`12^3 = 1,728`,
`13^3 = 2,197`; `20^3 = 8,000`, `21^3 = 9,261`), and a fixed-fraction 3D cube
scales by `8x` per grid doubling rather than `4x`. Keeping `jelly` as a true
cube of side `0.25 * domain` aligned to cell boundaries gives `8^3 * 8 = 4,096`
on `32^3`, `16^3 * 8 = 32,768` on `64^3`, and `32^3 * 8 = 262,144` on `128^3`.

## Cantilever Euler-Bernoulli reference (`cantilever-small`)

Both `cantilever` and `cantilever-small` share the same cell-aligned beam box:

- Total box: `x in [0.125, 0.75] L_dom`, `y in [0.4375, 0.5625] L_dom`,
  `z in [0.4375, 0.5625] L_dom`.
- Pin plane: `pin_x = 0.25 * L_dom` (left `0.125 * L_dom`, i.e. 4 cells at
  `32^3` and 8 cells at `64^3`, lies strictly inside `x < pin_x` and inside
  `wall_lo = 3 * dx`).
- Free cantilever length: `L = 0.50 * L_dom` (`0.50 m` at default `L_dom = 1.0`).
- Cross-section: square `b = h = 0.125 * L_dom` (`0.125 m`),
  area `A = b * h = 0.015625 m^2`,
  second moment of area `I = b * h^3 / 12 = 2.0345052083e-5 m^4`.
- Distributed self-weight load (at default `rho = 1000 kg/m^3`,
  `|g| = 9.81 m/s^2`): `q = rho * |g| * A = 153.28125 N/m`.

The Euler-Bernoulli static tip deflection is:

$$\delta = \frac{q L^4}{8 E I} = \frac{3 \rho |g| L^4}{2 E h^2}$$

- `cantilever` (`E = 1e5 Pa`, default): linear formula gives `0.5886 m > L`
  (large nonlinear deflection; intended for visual and timing runs).
- `cantilever-small` (`E = 5e6 Pa`, 50x stiffer, set by `apply_scene_params`):
  `delta = 0.011772 m` (`2.35%` of `L`, `0.377 * dx` at `32^3`, `0.753 * dx` at
  `64^3`), squarely in the small-deflection regime for Lane C's Q-vs-CK accuracy
  comparison under grid refinement.

## Scheduling probes (`uniform` vs `clustered`)

Both probes have identical particle count `N = 2 * cells^2 * ppc`:

- `uniform`: places **1 particle per cell** at cell centre
  `(i + 0.5, j + 0.5, k + 0.5) * dx`, choosing `N` distinct interior cells
  `cell(p) = floor(p * interior^3 / N)` across `[3, cells - 3)^3` (93.2% of
  interior cells on `32^3`, 33.6% on `64^3`). Max occupancy = **1 particle/cell**.
- `clustered`: places **64 particles per cell** on a `4 x 4 x 4` regular lattice
  at offsets `{0.125, 0.375, 0.625, 0.875}^3 * dx`, packed into 4 disjoint
  clumps centred at `(0.25, 0.35, 0.25)`, `(0.75, 0.35, 0.75)`,
  `(0.25, 0.65, 0.75)`, `(0.75, 0.65, 0.25)` times `domain` (`4 x 4 x 4` cells
  per clump on `32^3`, `256` cells per clump on `64^3`). Max occupancy =
  **64 particles/cell** (`64x` higher than `uniform`).

## Initial-state viewer screenshots (`32^3`, placeholder physics)

| Scene | Preview |
|---|---|
| `block` | ![block](img/scene-block.png) |
| `jelly` | ![jelly](img/scene-jelly.png) |
| `cantilever` | ![cantilever](img/scene-cantilever.png) |
| `cantilever-small` | ![cantilever-small](img/scene-cantilever-small.png) |
| `uniform` | ![uniform](img/scene-uniform.png) |
| `clustered` | ![clustered](img/scene-clustered.png) |
| `jelly-wall` (real physics, after the impact) | ![jelly-wall](img/scene-jelly-wall.png) |
| `jelly-collide` (real physics, after the collision) | ![jelly-collide](img/scene-jelly-collide.png) |
