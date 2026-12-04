#include "sim/cpu_stub.hpp"

namespace ckmpm {

void cpu_stub_step(ParticleState& state, const SimParams& params,
                   const Derived& derived) {
  const double dt = derived.dt;
  for (size_t p = 0; p < state.size(); ++p) {
    glm::dvec3 v = state.v[p] + (params.gravity * dt);
    glm::dvec3 x = state.x[p] + (v * dt);
    for (int axis = 0; axis < 3; ++axis) {
      // Written as !(x >= lo) so a NaN position is clamped too (v stays as
      // it is elsewhere, so check_validity still sees any NaN velocity).
      if (!(x[axis] >= derived.wall_lo)) {
        x[axis] = derived.wall_lo;
        v[axis] = 0.0;
      } else if (!(x[axis] <= derived.wall_hi)) {
        x[axis] = derived.wall_hi;
        v[axis] = 0.0;
      }
    }
    state.x[p] = x;
    state.v[p] = v;
  }
  state.step += 1;
  state.time += dt;
}

}  // namespace ckmpm
