#include "sim/sim_params.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

using ckmpm::derive;
using ckmpm::Derived;
using ckmpm::Kernel;
using ckmpm::SimParams;

static_assert(sizeof(ckmpm::gpu::SimUniforms) == 160);
static_assert(offsetof(ckmpm::gpu::SimUniforms, wall_hi) == 128);
static_assert(offsetof(ckmpm::gpu::SimUniforms, pin) == 144);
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

TEST_CASE("placeholder_physics: both kernels use real GPU physics") {
  static_assert(!ckmpm::placeholder_physics(ckmpm::Kernel::Quadratic));
  static_assert(!ckmpm::placeholder_physics(ckmpm::Kernel::Compact));
  CHECK_FALSE(ckmpm::placeholder_physics(ckmpm::Kernel::Quadratic));
  CHECK_FALSE(ckmpm::placeholder_physics(ckmpm::Kernel::Compact));
}

TEST_CASE("make_uniforms: pin disabled when unset, enabled when set") {
  SimParams p;
  const Derived d = derive(p);
  const auto u_unset = ckmpm::make_uniforms(p, d, 10);
  CHECK(u_unset.pin.x == 0.0F);
  CHECK(u_unset.pin.y == 0.0F);

  p.pin_x = 0.25;
  const auto u_set = ckmpm::make_uniforms(p, d, 10);
  CHECK(u_set.pin.x == doctest::Approx(0.25F));
  CHECK(u_set.pin.y == 1.0F);

  p.pin_x = 0.0;
  const auto u_zero = ckmpm::make_uniforms(p, d, 10);
  CHECK(u_zero.pin.x == 0.0F);
  CHECK(u_zero.pin.y == 1.0F);
}

TEST_CASE("shared bindings and empty bin sentinel") {
  CHECK(ckmpm::gpu::kBindAffine == 6);
  CHECK(ckmpm::gpu::kBindBinHead == 7);
  CHECK(ckmpm::gpu::kBindBinNext == 8);
  CHECK(ckmpm::gpu::kBindCounters == 9);
  CHECK(ckmpm::gpu::kEmptyBin == 0xFFFF'FFFFU);
}

TEST_CASE("compact kernel K1 identities") {
  const auto k1 = [](double r) {
    const double a = std::abs(r);
    if (a >= 1.0) {
      return 0.0;
    }
    return (1.0 - a) +
           (std::sin(2.0 * std::numbers::pi * a) / (2.0 * std::numbers::pi));
  };
  const auto dk1 = [](double r) {
    const double a = std::abs(r);
    if (a >= 1.0 || a == 0.0) {
      return 0.0;
    }
    const double s = r < 0.0 ? -1.0 : 1.0;
    return s * (std::cos(2.0 * std::numbers::pi * a) - 1.0);
  };

  CHECK(k1(0.0) == doctest::Approx(1.0));
  CHECK(k1(1.0) == doctest::Approx(0.0).epsilon(1e-15));
  CHECK(dk1(0.0) == doctest::Approx(0.0));
  CHECK(dk1(1.0) == doctest::Approx(0.0).epsilon(1e-15));
  CHECK(std::abs(dk1(0.5)) == doctest::Approx(2.0));

  for (int i = 0; i <= 100; ++i) {
    const double u = static_cast<double>(i) / 100.0;
    CHECK(k1(u) + k1(1.0 - u) == doctest::Approx(1.0).epsilon(1e-14));
  }

  // Linear moment cancellation across the two staggered grids:
  // 0.5 * sum_{g in {+0.25, -0.25}} sum_{o in {0, 1}} w_go * d_go == 0.
  for (int i = 0; i <= 40; ++i) {
    const double x = 5.0 + (static_cast<double>(i) / 40.0);
    double moment = 0.0;
    for (const double g_off : std::array{0.25, -0.25}) {
      const double b = std::floor(x - g_off);
      const double u = x - (b + g_off);
      const double w0 = k1(u);
      const double w1 = 1.0 - w0;
      const double d0 = (b + g_off) - x;
      const double d1 = (b + 1.0 + g_off) - x;
      moment += 0.5 * ((w0 * d0) + (w1 * d1));
    }
    CHECK(moment == doctest::Approx(0.0).epsilon(1e-14));
  }
}

TEST_CASE("valid_coop_width: powers of two from 8 to 128") {
  for (const uint32_t w : {8U, 16U, 32U, 64U, 128U}) {
    CHECK(ckmpm::valid_coop_width(w));
  }
  for (const uint32_t w : {0U, 1U, 4U, 24U, 48U, 256U}) {
    CHECK_FALSE(ckmpm::valid_coop_width(w));
  }
  CHECK(ckmpm::SimParams{}.coop_width == ckmpm::gpu::kCoopWorkgroupSize);
}

TEST_CASE("default_coop_width: 16 for CK, 32 for Q") {
  CHECK(ckmpm::default_coop_width(ckmpm::Kernel::Compact) == 16U);
  CHECK(ckmpm::default_coop_width(ckmpm::Kernel::Quadratic) == 32U);
  CHECK(ckmpm::valid_coop_width(
      ckmpm::default_coop_width(ckmpm::Kernel::Compact)));
}

TEST_CASE("make_uniforms: G-cser strategy id") {
  ckmpm::SimParams p{};
  p.strategy = ckmpm::Strategy::GCser;
  const auto u = ckmpm::make_uniforms(p, ckmpm::derive(p), 10);
  CHECK(ckmpm::gpu::kStrategyGCser == 3U);
  CHECK(u.counts.w == ckmpm::gpu::kStrategyGCser);
}
