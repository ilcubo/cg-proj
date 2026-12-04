#include "sim/sim_params.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <cstddef>

using ckmpm::derive;
using ckmpm::Derived;
using ckmpm::Kernel;
using ckmpm::SimParams;

static_assert(sizeof(ckmpm::gpu::SimUniforms) == 144);
static_assert(offsetof(ckmpm::gpu::SimUniforms, wall_hi) == 128);
static_assert(sizeof(ckmpm::gpu::SimPush) == 8);

namespace {

bool near_rel(double a, double b, double rel) {
  return std::abs(a - b) <= rel * std::abs(b);
}

}  // namespace

TEST_CASE("derive: defaults") {
  const SimParams p;
  const Derived d = derive(p);
  const double dx = 1.0 / 32.0;
  CHECK(d.dx == dx);
  CHECK(d.inv_dx == 32.0);
  CHECK(near_rel(d.mu, 38461.538, 1e-6));
  CHECK(near_rel(d.lambda, 57692.308, 1e-6));
  CHECK(d.particle_volume == dx * dx * dx / 8.0);
  CHECK(d.particle_mass == 1000.0 * dx * dx * dx / 8.0);
  const double c = std::sqrt((d.lambda + (2.0 * d.mu)) / 1000.0);
  CHECK(near_rel(d.dt, 0.3 * dx / c, 1e-12));
  CHECK(d.wall_lo == 3.0 * dx);
  CHECK(d.wall_hi == 1.0 - (3.0 * dx));
  CHECK(d.nodes_per_axis == 33);
  CHECK(d.nodes_per_grid == 33U * 33U * 33U);
  CHECK(d.num_grids == 1);
}

TEST_CASE("derive: compact kernel uses two grids offset by a quarter cell") {
  SimParams p;
  p.kernel = Kernel::Compact;
  const Derived d = derive(p);
  CHECK(d.num_grids == 2);
  const auto u = ckmpm::make_uniforms(p, d, 100);
  CHECK(u.grid_offset[0].x == 0.25F);
  CHECK(u.grid_offset[1].x == -0.25F);
  CHECK(u.counts.x == 100);
  CHECK(u.counts.y == 2);
  CHECK(u.counts.z == ckmpm::gpu::kKernelCompact);
}

TEST_CASE("make_uniforms: quadratic has one grid at offset zero") {
  const SimParams p;
  const Derived d = derive(p);
  const auto u = ckmpm::make_uniforms(p, d, 7);
  CHECK(u.grid_offset[0].x == 0.0F);
  CHECK(u.counts.y == 1);
  CHECK(u.counts.z == ckmpm::gpu::kKernelQuadratic);
  CHECK(u.grid_dims.w == 33U * 33U * 33U);
  CHECK(u.gravity_dt.y == doctest::Approx(-9.81F));
  CHECK(u.gravity_dt.w == doctest::Approx(static_cast<float>(d.dt)));
}

TEST_CASE("derive: dt_override wins over the CFL estimate") {
  SimParams p;
  p.dt_override = 1e-4;
  CHECK(derive(p).dt == 1e-4);
}

TEST_CASE("placeholder_physics: both kernels are placeholders in the base") {
  static_assert(ckmpm::placeholder_physics(ckmpm::Kernel::Quadratic));
  static_assert(ckmpm::placeholder_physics(ckmpm::Kernel::Compact));
  CHECK(ckmpm::placeholder_physics(ckmpm::Kernel::Compact));
}
