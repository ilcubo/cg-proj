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

`--trace` also records kinetic, elastic (neo-Hookean `Psi(F) V0`) and
gravitational energy of the GPU state, and of the CPU reference with
`--check-every`. Total energy must never grow beyond FP32 noise; the drop
over a run measures numerical dissipation plus, in drops onto the floor, the
energy lost at the slip wall. The two are not separated yet.
