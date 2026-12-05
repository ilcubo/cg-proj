#pragma once

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

namespace ckmpm {

// 1D quadratic B-spline weights for local coordinate u in [0.5, 1.5).
std::array<double, 3> quadratic_weights_1d(double u);

// 1D compact kernel K1(r) = 1 - |r| + sin(2*pi*|r|)/(2*pi) for |r| < 1, else 0.
double compact_k1(double r);

// 1D compact kernel weights for local coordinate u in [0, 1): {K1(u), 1 -
// K1(u)}.
std::array<double, 2> compact_weights_1d(double u);

// CK MLS inertia D_p = sum_g sum_i w_ip * d_ip * d_ip^T over both staggered
// grids (16 nodes total). Half-inertia used in P2G is D_hat_p = 0.5 * D_p.
glm::dmat3 compact_inertia_D(glm::dvec3 x_p, const Derived& derived);

// Double-precision CPU MPM, same conventions as the GPU (grid offsets, node
// indexing, wall planes, dt) via derive(params). Owns its grid workspace
// (allocated once in the constructor).
class CpuReference {
 public:
  explicit CpuReference(const SimParams& params);

  void step(ParticleState& state);  // one substep; advances state.step/time
  void run(ParticleState& state, uint32_t n);  // n substeps

  [[nodiscard]] const SimParams& params() const;
  [[nodiscard]] const Derived& derived() const;

  // Grid after the last step's grid update (for tests): per grid g, per node,
  // (velocity xyz, mass). Size num_grids * nodes_per_grid.
  [[nodiscard]] std::span<const glm::dvec4> grid() const;

  // Diagnostics from the most recent step().
  [[nodiscard]] uint64_t last_clamp_count() const;
  [[nodiscard]] uint64_t last_invalid_J_count() const;

 private:
  SimParams params_;
  Derived derived_;
  std::vector<glm::dvec4> grid_;
  uint64_t last_clamp_count_ = 0;
  uint64_t last_invalid_J_count_ = 0;
};

}  // namespace ckmpm
