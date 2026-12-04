#pragma once

#include <glm/vec3.hpp>

#include <string_view>

#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

namespace ckmpm {

// A grid cell is filled when its lower corner lies in [lo, hi); each filled
// cell gets 8 particles at offsets {0.25, 0.75}^3 * dx (no jitter, so the
// layout is deterministic). Throws std::invalid_argument if params.ppc != 8, or
// if the box is not inside [wall_lo, wall_hi] on every axis.
ParticleState make_block(const SimParams& params, glm::dvec3 lo, glm::dvec3 hi);

// "block": [0.35, 0.65] x [0.5, 0.8] x [0.35, 0.65] times params.domain.
// Throws std::invalid_argument for an unknown name.
ParticleState make_scene(const SimParams& params, std::string_view name);

}  // namespace ckmpm
