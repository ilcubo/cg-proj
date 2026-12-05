#pragma once

#include <glm/vec3.hpp>

#include <span>
#include <string_view>

#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

namespace ckmpm {

// A grid cell is filled when its lower corner lies in [lo, hi); each filled
// cell gets 8 particles at offsets {0.25, 0.75}^3 * dx (no jitter, so the
// layout is deterministic). Throws std::invalid_argument if params.ppc != 8, or
// if the box is not inside [wall_lo, wall_hi] on every axis.
ParticleState make_block(const SimParams& params, glm::dvec3 lo, glm::dvec3 hi);

// All scene names, for the CLI help and the viewer's scene picker.
std::span<const std::string_view> scene_names();

// Scene-specific parameters (e.g. pin_x for the cantilever); call before
// derive()/make_scene. Throws std::invalid_argument for unknown names.
void apply_scene_params(SimParams& params, std::string_view name);

// Procedural scene generator. Throws std::invalid_argument for an unknown name,
// listing all valid scene names.
ParticleState make_scene(const SimParams& params, std::string_view name);

}  // namespace ckmpm
