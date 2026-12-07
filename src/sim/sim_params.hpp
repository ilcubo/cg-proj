#pragma once

#include <glm/vec3.hpp>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "shared/sim_shared.h"

namespace ckmpm {

enum class Kernel : uint8_t { Quadratic, Compact };
// GCser (contiguous bins, one thread per node) is the ablation between G-link
// and G-coop: G-coop's bins without the cooperative workgroup.
enum class Strategy : uint8_t { GLink, GCoop, SAtom, GCser };

// User-facing simulation parameters (SI units).
struct SimParams {
  double domain = 1.0;  // cube side length in m
  uint32_t cells = 32;  // grid cells per axis
  uint32_t ppc = 8;     // particles per cell
  double E = 1e5;       // Young's modulus
  double nu = 0.3;      // Poisson's ratio
  double rho = 1000.0;
  glm::dvec3 gravity{0.0, -9.81, 0.0};
  double cfl = 0.3;
  std::optional<double> dt_override;
  Kernel kernel = Kernel::Quadratic;
  Strategy strategy = Strategy::GLink;
  // G-coop workgroup width (threads per grid node); valid_coop_width().
  // The CLI and the viewer default it per kernel: default_coop_width().
  uint32_t coop_width = gpu::kCoopWorkgroupSize;
  // Fused grid dispatch (CK only has more than one grid): record clear_grid,
  // the gather p2g passes and grid_update as one dispatch over every grid
  // instead of one dispatch per grid, dropping the barrier between the grids
  // of a pass. Same arithmetic per node (runs differ only by the usual
  // atomic bin-fill ordering, as runs without it do).
  // The G-coop scan stays per grid: its scratch levels are shared.
  bool fuse_grids = false;
  // Pinned plane (spec section 5): grid nodes at x < pin_x (m) keep zero
  // velocity, on every grid. Unset: nothing is pinned. Set by the cantilever
  // scene; applied by the GPU grid update and the CPU reference.
  std::optional<double> pin_x;
};

// True while the GPU passes for `kernel` are placeholders (ballistic g2p, no
// P2G physics; docs/methods/sim-base.md). Lane B flips one kernel at a time as
// its real passes land, so a placeholder timing is never labelled real.
inline constexpr std::array<bool, 2> kPlaceholderPhysics{
    false,  // Kernel::Quadratic
    false,  // Kernel::Compact
};
constexpr bool placeholder_physics(Kernel kernel) {
  return kPlaceholderPhysics.at(static_cast<size_t>(kernel));
}

// G-coop widths the shader supports: powers of two in [8, 128] (the
// shared-memory reduction halves the width each round).
constexpr bool valid_coop_width(uint32_t width) {
  return width >= 8U && width <= 128U && (width & (width - 1U)) == 0U;
}

// Default G-coop width per kernel: 16 for CK, 32 for Q. CK's best width was
// 8-16 on Iris Xe (W = 32 is 19-51 % slower) and within 2.5 % of 32 on the
// RTX 3050 (docs/methods/p2g-strategies.md section 6).
constexpr uint32_t default_coop_width(Kernel kernel) {
  return kernel == Kernel::Compact ? 16U : gpu::kCoopWorkgroupSize;
}

// Quantities computed from SimParams.
struct Derived {
  double dx, inv_dx, dt, mu, lambda;
  double particle_volume, particle_mass;
  double wall_lo, wall_hi;  // wall planes (same on every axis), in m
  uint32_t num_grids, nodes_per_axis, nodes_per_grid;
};

// Throws std::invalid_argument for cells == 0, ppc == 0, a non-positive
// domain, nu outside (-1, 0.5) or a non-positive E or rho.
Derived derive(const SimParams& params);

// Rounds to float32 for the GPU. Grid convention: nodes per axis = cells + 1;
// the quadratic kernel has one grid at offset 0, the compact kernel two grids
// at +0.25 and -0.25 cells.
gpu::SimUniforms make_uniforms(const SimParams& params, const Derived& derived,
                               uint32_t num_particles);

}  // namespace ckmpm
