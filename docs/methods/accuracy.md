# Accuracy measurements

How the accuracy side of the research question ("what does CK cost or gain
in accuracy?") is measured. Results live in `docs/results/`.

## 1. GPU vs CPU reference (correctness, spec section 8)

`ckmpm --run --check-every <n>` steps the FP64 `CpuReference` alongside the
GPU and compares the two every `n` steps (`compare()` in
`src/sim/metrics.hpp`). It checks that the GPU implements the equations; it
says nothing about how close either is to physics. Long contact-rich runs
diverge chaotically (FP32 vs FP64 rounding grows exponentially), so the
result is the **first violating step**, never a looser tolerance.

## 2. Analytic reference: cantilever (accuracy vs physics)

Scene `cantilever-small` (geometry and the derivation of `q`, `I`:
`docs/methods/scenes.md`), released from rest under gravity with no damping.

- **Probe.** `--trace` records `tip_dy_m`, the mean y displacement of the
  particle layer whose initial x is within half a cell of the beam's free
  end (`tip_layer()`, `mean_dy()` in `src/sim/metrics.hpp`). Averaging over
  the layer removes the cross-section's own deformation from the signal.
- **Static deflection.** Without damping the tip oscillates about the static
  deflection, so `scripts/accuracy/cantilever.py` takes the mean of `tip_dy_m`
  over a whole number of periods: crossings of the current mean bound the
  window, and the mean is recomputed over it (3 passes). With the slow
  numerical damping seen in practice (< 8 % amplitude loss over 6 periods)
  the bias from a decaying oscillation is negligible.
- **Frequency.** Whole periods / time between the first and last upward
  crossing.
- **Reference.** Euler–Bernoulli `delta = qL^4/(8EI)` and
  `f1 = (1.8751^2 / 2 pi L^2) sqrt(EI / rho A)`, and Timoshenko
  `delta + qL^2 / (2 k G A)` with Cowper's `k = 10(1+nu)/(12+11nu)` for a
  rectangle. The beam is stubby (`L/h = 4`), so Timoshenko (+6.4 %) is the
  reference used for the deflection error. No closed-form Timoshenko
  frequency is computed; the Euler–Bernoulli `f1` is an upper bound.
- **Known gaps** (not separated in the results): the pinned plane holds grid
  nodes at `x < pin_x`, not the beam's material, so the root is not a
  perfect clamp; the beam is a 3D neo-Hookean solid (small strain here, det F
  >= 0.978), not an ideal beam.

## 3. Energy

`--trace` records kinetic, elastic (neo-Hookean `Psi(F) V0`) and
gravitational energy of the GPU state, and of the CPU reference with
`--check-every`. The drop over a run measures numerical dissipation plus, in
drops onto the floor, the energy lost at the walls.

- **Monotonicity.** Sampled every 50 steps no run gains energy. Sampled
  every 5 steps small transient rises appear (<= 0.3 % of the initial energy):
  the explicit integrator's energy oscillates around the falling trend. A
  rise that persists would be a bug.
- **Walls vs bulk.** Per-node wall bookkeeping does not work: the velocity a
  wall cancels includes the step's elastic impulse, whose energy stays as
  strain energy (tried; it "removed" 7x more energy than was lost). Instead,
  `scripts/accuracy/energy_split.py` uses the `min_wall_gap_m` trace column
  to classify each interval as flight (every particle farther from every wall
  than the kernel's reach, Q 1.5 dx and CK 0.75 dx, plus 0.5 dx margin) or
  contact, and reports the loss in each and in the first contact episode.
  Contact loss also contains the bulk loss during contact, so it bounds the
  wall loss from above.

## 4. Validity (mass, det F, finiteness)

`--trace` also records `grid_mass_rel_err`: after a step the GPU grid is read
back, each grid's FP32 node masses are summed in FP64 and compared with the
particle mass (`grid_mass_rel_err()` in `src/sim/metrics.hpp`), worst grid
reported. Particle masses are constant, so this is the P2G accumulation
error; the spec limit is 1e-4. det F and finiteness come from
`check_validity()` (`min_det_F` column).

## 5. Wall condition vs bulk: the mirror test

To tell whether a loss comes from the slip-wall condition, the same impact is
run against a wall (`jelly-wall`) and against a mirror image (`jelly-collide`,
two cubes whose lattices are mirror images about `x = domain / 2`). Up to
maximum compression (first kinetic-energy minimum,
`scripts/accuracy/compression_loss.py`) both are the same continuum problem,
so any difference is due to the wall condition.
