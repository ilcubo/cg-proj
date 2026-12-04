#pragma once

#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

namespace ckmpm {

// Placeholder physics, the same rule as the GPU g2p placeholder: v += g * dt;
// x += v * dt; then per axis, if x < wall_lo then x = wall_lo and that
// velocity component is 0 (likewise for wall_hi). A NaN coordinate counts as
// below wall_lo. F and C are left alone.
// step += 1, time += dt.
void cpu_stub_step(ParticleState& state, const SimParams& params,
                   const Derived& derived);

}  // namespace ckmpm
