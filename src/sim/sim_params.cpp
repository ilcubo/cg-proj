#include "sim/sim_params.hpp"

#include <cmath>
#include <stdexcept>

namespace ckmpm {

namespace {

constexpr double kWallCells = 3.0;  // walls sit this many cells inside

uint32_t strategy_code(Strategy strategy) {
  switch (strategy) {
    case Strategy::GLink:
      return gpu::kStrategyGLink;
    case Strategy::GCoop:
      return gpu::kStrategyGCoop;
    case Strategy::SAtom:
      return gpu::kStrategySAtom;
    case Strategy::GCser:
      return gpu::kStrategyGCser;
    case Strategy::SAtomFx:
      return gpu::kStrategySAtomFx;
  }
  throw std::invalid_argument("strategy_code: unknown Strategy");
}

}  // namespace

Derived derive(const SimParams& params) {
  if (params.cells == 0 || params.ppc == 0 || !(params.domain > 0.0) ||
      !(params.E > 0.0) || !(params.rho > 0.0) || !(params.nu > -1.0) ||
      !(params.nu < 0.5)) {
    throw std::invalid_argument("derive: invalid SimParams");
  }
  Derived d{};
  d.dx = params.domain / params.cells;
  d.inv_dx = 1.0 / d.dx;
  d.mu = params.E / (2.0 * (1.0 + params.nu));
  d.lambda =
      params.E * params.nu / ((1.0 + params.nu) * (1.0 - (2.0 * params.nu)));
  const double wave_speed = std::sqrt((d.lambda + (2.0 * d.mu)) / params.rho);
  d.dt = params.dt_override.value_or(params.cfl * d.dx / wave_speed);
  d.particle_volume = d.dx * d.dx * d.dx / params.ppc;
  d.particle_mass = params.rho * d.particle_volume;
  d.wall_lo = kWallCells * d.dx;
  d.wall_hi = params.domain - (kWallCells * d.dx);
  d.num_grids = params.kernel == Kernel::Compact ? 2U : 1U;
  d.nodes_per_axis = params.cells + 1U;
  d.nodes_per_grid = d.nodes_per_axis * d.nodes_per_axis * d.nodes_per_axis;
  return d;
}

gpu::SimUniforms make_uniforms(const SimParams& params, const Derived& derived,
                               uint32_t num_particles) {
  const auto f = [](double v) { return static_cast<float>(v); };
  gpu::SimUniforms u{};
  u.gravity_dt = {f(params.gravity.x), f(params.gravity.y), f(params.gravity.z),
                  f(derived.dt)};
  u.h = {f(derived.dx), f(derived.inv_dx), f(derived.particle_mass),
         f(derived.particle_volume)};
  const float fx_scale =
      params.strategy == Strategy::SAtomFx
          ? std::ldexp(1.0F, static_cast<int>(params.fx_scale_log2))
          : 0.0F;
  u.material = {f(derived.mu), f(derived.lambda), f(params.rho), fx_scale};
  u.grid_dims = {derived.nodes_per_axis, derived.nodes_per_axis,
                 derived.nodes_per_axis, derived.nodes_per_grid};
  const bool compact = params.kernel == Kernel::Compact;
  u.counts = {num_particles, derived.num_grids,
              compact ? gpu::kKernelCompact : gpu::kKernelQuadratic,
              strategy_code(params.strategy)};
  if (compact) {
    u.grid_offset[0] = {0.25F, 0.25F, 0.25F, 0.0F};
    u.grid_offset[1] = {-0.25F, -0.25F, -0.25F, 0.0F};
  }
  const float lo = f(derived.wall_lo);
  const float hi = f(derived.wall_hi);
  u.wall_lo = {lo, lo, lo, 0.0F};
  u.wall_hi = {hi, hi, hi, 0.0F};
  if (params.pin_x.has_value()) {
    u.pin = {f(*params.pin_x), 1.0F, 0.0F, 0.0F};
  }
  return u;
}

}  // namespace ckmpm
