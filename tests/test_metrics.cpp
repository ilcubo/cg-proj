#include "sim/metrics.hpp"
#include "sim/sim_params.hpp"
#include "sim/particles.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <limits>
#include <stdexcept>
#include <vector>

using namespace ckmpm;

namespace {

ParticleState sample() {
  ParticleState s = ParticleState::with_count(4);
  for (size_t i = 0; i < 4; ++i) {
    const auto k = static_cast<double>(i + 1);
    s.x[i] = {0.1 * k, 0.2, 0.3};
    s.v[i] = {k, -k, 0.5};
  }
  return s;
}

}  // namespace

TEST_CASE("compare: identical states have zero error") {
  const ParticleState a = sample();
  const Errors e = compare(a, a, 1.0, 1e-6);
  CHECK(e.pos_rmse_norm == 0.0);
  CHECK(e.vel_rel_l2 == 0.0);
  CHECK(e.F_rel_fro == 0.0);
  CHECK(within(e, kTolerance));
}

TEST_CASE("compare: a uniform shift of 1e-3 domain is 1e-3 position error") {
  const ParticleState ref = sample();
  ParticleState test = ref;
  for (auto& x : test.x) {
    x.x += 2e-3;  // domain 2.0
  }
  const Errors e = compare(test, ref, 2.0, 1e-6);
  CHECK(e.pos_rmse_norm == doctest::Approx(1e-3));
}

TEST_CASE("compare: velocity and F errors are relative") {
  const ParticleState ref = sample();
  ParticleState test = ref;
  for (auto& v : test.v) {
    v *= 1.01;
  }
  for (auto& f : test.F) {
    f *= 1.02;
  }
  const Errors e = compare(test, ref, 1.0, 1e-6);
  CHECK(e.vel_rel_l2 == doctest::Approx(0.01));
  CHECK(e.F_rel_fro == doctest::Approx(0.02));
  CHECK_FALSE(within(e, kTolerance));
}

TEST_CASE("compare: zero reference velocity uses the floor, no NaN") {
  const ParticleState a = ParticleState::with_count(5);
  const Errors e = compare(a, a, 1.0, 0.01);
  CHECK(e.vel_rel_l2 == 0.0);
  ParticleState b = a;
  b.v[0].x = 1e-9;
  const Errors f = compare(b, a, 1.0, 0.01);
  CHECK(f.vel_rel_l2 > 0.0);
  CHECK(f.vel_rel_l2 < 1.0);
}

TEST_CASE("compare: a settled scene's FP32-sized velocity noise passes") {
  // Reference at rest up to 1e-5 m/s; the test differs by 1e-5 m/s per
  // particle. Against a floor of |g| dt per particle this is far inside the
  // 1e-2 tolerance; against the norm of the reference alone it would be ~1.
  const size_t n = 100;
  ParticleState ref = ParticleState::with_count(n);
  ParticleState test = ParticleState::with_count(n);
  for (size_t p = 0; p < n; ++p) {
    ref.v[p].y = 1e-5;
    test.v[p].y = 2e-5;
  }
  const double scale = 9.81 * 8e-4;
  const Errors e = compare(test, ref, 1.0, scale);
  CHECK(e.vel_rel_l2 == doctest::Approx(1e-5 / scale));
  CHECK(e.vel_rel_l2 < kTolerance.vel_rel_l2);
}

TEST_CASE("velocity_scale is |g| dt") {
  const SimParams p;
  const Derived d = derive(p);
  CHECK(velocity_scale(p, d) == doctest::Approx(9.81 * d.dt));
}

TEST_CASE("compare: size mismatch throws") {
  CHECK_THROWS_AS(compare(ParticleState::with_count(2),
                          ParticleState::with_count(3), 1.0, 1e-6),
                  std::invalid_argument);
}

TEST_CASE("within: NaN is never within tolerance") {
  const double nan = std::numeric_limits<double>::quiet_NaN();
  CHECK_FALSE(within(Errors{nan, 0.0, 0.0}, kTolerance));
  CHECK_FALSE(within(Errors{0.0, nan, 0.0}, kTolerance));
  CHECK_FALSE(within(Errors{0.0, 0.0, nan}, kTolerance));
  CHECK(within(Errors{1e-3, 1e-2, 1e-2}, kTolerance));
  CHECK_FALSE(within(Errors{1.1e-3, 0.0, 0.0}, kTolerance));
}

TEST_CASE("check_validity: finite and min det F") {
  ParticleState s = ParticleState::with_count(3);
  s.F[1] = glm::dmat3(0.5);  // det 0.125
  const Validity v = check_validity(s);
  CHECK(v.finite);
  CHECK(v.min_det_F == doctest::Approx(0.125));

  s.x[2].y = std::numeric_limits<double>::quiet_NaN();
  CHECK_FALSE(check_validity(s).finite);

  s = ParticleState::with_count(1);
  s.v[0].z = std::numeric_limits<double>::infinity();
  CHECK_FALSE(check_validity(s).finite);

  s = ParticleState::with_count(1);
  s.F[0] = glm::dmat3(-1.0);  // inverted element
  CHECK(check_validity(s).min_det_F < 0.0);
}

TEST_CASE("energies: kinetic, elastic, gravitational, and total") {
  const SimParams p{};
  const Derived d = derive(p);

  SUBCASE("empty state gives zeros") {
    const ParticleState empty;
    const Energies e = energies(empty, p, d);
    CHECK(e.kinetic == 0.0);
    CHECK(e.elastic == 0.0);
    CHECK(e.gravitational == 0.0);
    CHECK(e.total == 0.0);
  }

  SUBCASE("rest state at F = I gives zero kinetic and elastic energy") {
    ParticleState s = ParticleState::with_count(2);
    s.x[0] = {0.2, 0.5, 0.3};
    s.x[1] = {0.4, 1.5, 0.7};
    const Energies e = energies(s, p, d);
    CHECK(e.kinetic == 0.0);
    CHECK(e.elastic == 0.0);
    const double expected_grav = d.particle_mass * 9.81 * (0.5 + 1.5);
    CHECK(e.gravitational == doctest::Approx(expected_grav));
    CHECK(e.total == doctest::Approx(expected_grav));
  }

  SUBCASE("known kinetic and elastic deformation energy") {
    ParticleState s = ParticleState::with_count(2);
    s.x[0] = {0.1, 0.25, 0.3};
    s.x[1] = {0.2, 0.75, 0.4};
    s.v[0] = {1.0, -2.0, 2.0};  // |v|^2 = 9
    s.v[1] = {-3.0, 0.0, 4.0};  // |v|^2 = 25
    s.F[0] = glm::dmat3(1.0);   // Psi(I) = 0
    s.F[1] = glm::dmat3(1.0);
    s.F[1][0][0] = 1.5;
    s.F[1][1][1] = 0.8;
    s.F[1][2][2] = 1.0;

    const double expected_kin = 0.5 * d.particle_mass * (9.0 + 25.0);
    const double tr_ftf = (1.5 * 1.5) + (0.8 * 0.8) + 1.0;
    const double j = 1.5 * 0.8 * 1.0;
    const double ln_j = std::log(j);
    const double psi = (0.5 * d.mu * (tr_ftf - 3.0)) - (d.mu * ln_j) +
                       (0.5 * d.lambda * ln_j * ln_j);
    const double expected_el = psi * d.particle_volume;
    const double expected_grav = d.particle_mass * 9.81 * (0.25 + 0.75);

    const Energies e = energies(s, p, d);
    CHECK(e.kinetic == doctest::Approx(expected_kin));
    CHECK(e.elastic == doctest::Approx(expected_el));
    CHECK(e.gravitational == doctest::Approx(expected_grav));
    CHECK(e.total ==
          doctest::Approx(expected_kin + expected_el + expected_grav));
  }

  SUBCASE("zero gravity gives zero gravitational energy") {
    SimParams zero_g = p;
    zero_g.gravity = glm::dvec3(0.0);
    const Derived dz = derive(zero_g);
    ParticleState s = ParticleState::with_count(1);
    s.x[0] = {0.3, 0.8, 0.4};
    const Energies e = energies(s, zero_g, dz);
    CHECK(e.gravitational == 0.0);
    CHECK(e.total == 0.0);
  }

  SUBCASE("mismatched array sizes throw") {
    ParticleState bad = ParticleState::with_count(2);
    bad.v.pop_back();
    CHECK_THROWS_AS(energies(bad, p, d), std::invalid_argument);
  }
}

TEST_CASE("tip_layer: particles within half a cell of the largest x") {
  ParticleState s = ParticleState::with_count(5);
  s.x[0] = {0.10, 0.5, 0.5};
  s.x[1] = {0.70, 0.5, 0.5};
  s.x[2] = {0.74, 0.4, 0.5};  // within 0.5 * dx (0.025) of 0.745
  s.x[3] = {0.745, 0.6, 0.5};
  s.x[4] = {0.71, 0.5, 0.5};  // 0.035 away: outside
  const auto tip = tip_layer(s, 0.05);
  REQUIRE(tip.size() == 2);
  CHECK(tip[0] == 2U);
  CHECK(tip[1] == 3U);
  CHECK(tip_layer(ParticleState{}, 0.05).empty());
}

TEST_CASE("mean_dy: average vertical displacement of the chosen particles") {
  const ParticleState initial = sample();
  ParticleState now = initial;
  now.x[1].y -= 0.02;
  now.x[3].y -= 0.04;
  now.x[0].y += 1.0;  // not selected
  const std::vector<uint32_t> idx{1, 3};
  CHECK(mean_dy(now, initial, idx) == doctest::Approx(-0.03));
  CHECK(mean_dy(now, initial, {}) == 0.0);
}

TEST_CASE("min_wall_gap: smallest distance from any particle to any wall") {
  SimParams p{};
  p.cells = 32;
  const Derived d = derive(p);  // walls at 3 dx and 1 - 3 dx on every axis
  ParticleState s = ParticleState::with_count(2);
  s.x[0] = {0.5, 0.5, 0.5};
  s.x[1] = {0.5, d.wall_lo + 0.01, 0.5};
  CHECK(min_wall_gap(s, d) == doctest::Approx(0.01));
  s.x[1] = {d.wall_hi - 0.002, 0.5, 0.5};
  CHECK(min_wall_gap(s, d) == doctest::Approx(0.002));
  s.x[1] = {0.5, 0.5, d.wall_lo - 0.003};  // past the wall: negative
  CHECK(min_wall_gap(s, d) == doctest::Approx(-0.003));
  CHECK(min_wall_gap(ParticleState{}, d) ==
        std::numeric_limits<double>::infinity());
}

TEST_CASE("grid_mass_rel_err: worst grid's relative mass error") {
  // Two grids of 3 nodes; total particle mass 2.0.
  const std::vector<glm::vec4> grid{
      {0, 0, 0, 1.0F}, {0, 0, 0, 0.5F}, {0, 0, 0, 0.5F},     // exact
      {0, 0, 0, 1.0F}, {0, 0, 0, 0.5F}, {0, 0, 0, 0.502F}};  // +0.1 %
  CHECK(grid_mass_rel_err(grid, 2, 3, 2.0) ==
        doctest::Approx(1e-3).epsilon(1e-3));
  CHECK(grid_mass_rel_err(std::span(grid).first(3), 1, 3, 2.0) == 0.0);
  CHECK_THROWS_AS((void)grid_mass_rel_err(grid, 3, 3, 2.0),
                  std::invalid_argument);
}
