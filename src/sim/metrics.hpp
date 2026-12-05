#pragma once

#include <glm/vec4.hpp>

#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

#include <cstdint>
#include <span>
#include <vector>

namespace ckmpm {

// Accuracy of `test` against a reference (spec section 8).
struct Errors {
  double pos_rmse_norm;  // sqrt(mean |dx|^2) / domain
  double vel_rel_l2;     // |dv|_2 / max(|v_ref|_2, velocity_scale sqrt(n))
  double F_rel_fro;      // |dF|_F / |F_ref|_F
};

// `velocity_scale` (m/s) floors the velocity denominator per particle, so a
// reference at rest (or settled, where FP32 noise dominates) does not blow
// the ratio up; pass velocity_scale(params, derived).
// Throws std::invalid_argument if the particle counts differ. Two empty states
// compare as zero error.
Errors compare(const ParticleState& test, const ParticleState& ref,
               double domain, double velocity_scale);

// |g| dt: the velocity one substep of gravity adds, the natural noise scale of
// a settled scene.
double velocity_scale(const SimParams& params, const Derived& derived);

// Validity of one state: no NaN/Inf anywhere, and the smallest det F (ignoring
// NaN entries; +inf for no particles).
struct Validity {
  bool finite;
  double min_det_F;
};

Validity check_validity(const ParticleState& state);

// Spec section 8: position RMSE <= 1e-3 (normalized), velocity L2 <= 1e-2,
// F Frobenius <= 1e-2.
inline constexpr Errors kTolerance{
    .pos_rmse_norm = 1e-3,
    .vel_rel_l2 = 1e-2,
    .F_rel_fro = 1e-2,
};

// True iff every error is <= its tolerance; false if any is NaN.
bool within(const Errors& errors, const Errors& tolerance);

// Mechanical energies of one particle state (joules). Elastic is summed
// neo-Hookean Psi(F) * V_p0; gravitational is -m_p * dot(g, x_p) (equals
// +m_p * |g| * y for g = (0, -|g|, 0), relative to y = 0).
struct Energies {
  double kinetic;
  double elastic;
  double gravitational;
  double total;
};

// Throws std::invalid_argument if state's x/v/F sizes differ.
Energies energies(const ParticleState& state, const SimParams& params,
                  const Derived& derived);

// Free-end probe for beam scenes: indices (ascending) of the particles whose
// initial x lies within half a cell of the largest initial x, i.e. the last
// particle layer of a beam that is long along x. Empty for no particles.
std::vector<uint32_t> tip_layer(const ParticleState& initial, double dx);

// Mean y displacement (m) of the particles `indices` between `initial` and
// `state` (same particle order); 0 for no indices.
double mean_dy(const ParticleState& state, const ParticleState& initial,
               std::span<const uint32_t> indices);

// Smallest signed distance (m) from any particle to any of the six wall
// planes (derived.wall_lo / wall_hi on every axis); negative if a particle is
// past a wall, +inf for no particles. Used to tell free flight from contact.
double min_wall_gap(const ParticleState& state, const Derived& derived);

// Validity (spec section 8, mass error <= 1e-4): relative difference between
// each grid's summed node mass (w of the GPU grid, after P2G) and the total
// particle mass, worst over the `num_grids` grids. Throws
// std::invalid_argument if grid.size() != num_grids * nodes_per_grid.
double grid_mass_rel_err(std::span<const glm::vec4> grid, uint32_t num_grids,
                         uint32_t nodes_per_grid, double total_mass);

}  // namespace ckmpm
