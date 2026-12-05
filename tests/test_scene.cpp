#include "sim/cpu_stub.hpp"
#include "sim/particles.hpp"
#include "sim/scene.hpp"
#include "sim/sim_params.hpp"

#include <doctest/doctest.h>

#include <cmath>
#include <stdexcept>

using namespace ckmpm;

TEST_CASE("make_scene block: 9x10x9 cells of 8 particles inside the walls") {
  const SimParams p;
  const Derived d = derive(p);
  const ParticleState s = make_scene(p, "block");
  CHECK(s.size() == 9U * 10U * 9U * 8U);
  CHECK(s.x.size() == s.size());
  CHECK(s.v.size() == s.size());
  CHECK(s.F.size() == s.size());
  CHECK(s.C.size() == s.size());
  CHECK(s.step == 0);
  CHECK(s.time == 0.0);
  const glm::dmat3 identity(1.0);
  const glm::dmat3 zero(0.0);
  for (size_t i = 0; i < s.size(); ++i) {
    for (int axis = 0; axis < 3; ++axis) {
      REQUIRE(s.x[i][axis] >= d.wall_lo);
      REQUIRE(s.x[i][axis] <= d.wall_hi);
    }
    REQUIRE(s.F[i] == identity);
    REQUIRE(s.C[i] == zero);
    REQUIRE(s.v[i] == glm::dvec3(0.0));
  }
}

TEST_CASE("make_scene block: first cell is x 12, y 16, z 12 at 0.25/0.75 dx") {
  const SimParams p;
  const double dx = derive(p).dx;
  const ParticleState s = make_scene(p, "block");
  CHECK(s.x.front() == glm::dvec3(12.25, 16.25, 12.25) * dx);
  CHECK(s.x[7] == glm::dvec3(12.75, 16.75, 12.75) * dx);
}

TEST_CASE("make_scene: unknown name throws") {
  CHECK_THROWS_AS(make_scene(SimParams{}, "teapot"), std::invalid_argument);
}

TEST_CASE("make_block: rejects ppc != 8 and boxes outside the walls") {
  SimParams p;
  p.ppc = 4;
  CHECK_THROWS_AS(make_block(p, {0.4, 0.4, 0.4}, {0.6, 0.6, 0.6}),
                  std::invalid_argument);
  const SimParams q;
  CHECK_THROWS_AS(make_block(q, {0.0, 0.4, 0.4}, {0.6, 0.6, 0.6}),
                  std::invalid_argument);
  CHECK_THROWS_AS(make_block(q, {0.4, 0.4, 0.4}, {0.6, 0.6, 0.95}),
                  std::invalid_argument);
}

TEST_CASE("cpu_stub_step: free fall under gravity") {
  const SimParams p;
  const Derived d = derive(p);
  ParticleState s = ParticleState::with_count(1);
  s.x[0] = {0.5, 0.5, 0.5};
  for (int i = 0; i < 10; ++i) {
    cpu_stub_step(s, p, d);
  }
  CHECK(s.step == 10);
  CHECK(s.time == doctest::Approx(10.0 * d.dt));
  CHECK(s.v[0].y == doctest::Approx(-9.81 * 10.0 * d.dt));
  CHECK(s.v[0].x == 0.0);
  CHECK(s.x[0].y < 0.5);
}

TEST_CASE("cpu_stub_step: a particle at the floor stays at wall_lo") {
  const SimParams p;
  const Derived d = derive(p);
  ParticleState s = ParticleState::with_count(1);
  s.x[0] = {0.5, d.wall_lo, 0.5};
  for (int i = 0; i < 5; ++i) {
    cpu_stub_step(s, p, d);
  }
  CHECK(s.x[0].y == d.wall_lo);
  CHECK(s.v[0].y == 0.0);
}

TEST_CASE("cpu_stub_step: the upper wall clamps too") {
  const SimParams p;
  const Derived d = derive(p);
  ParticleState s = ParticleState::with_count(1);
  s.x[0] = {d.wall_hi - 1e-9, 0.5, 0.5};
  s.v[0] = {1.0, 0.0, 0.0};
  cpu_stub_step(s, p, d);
  CHECK(s.x[0].x == d.wall_hi);
  CHECK(s.v[0].x == 0.0);
}

TEST_CASE("cpu_stub_step: a NaN position is put on the lower wall") {
  const SimParams p;
  const Derived d = derive(p);
  ParticleState s = ParticleState::with_count(1);
  s.x[0] = {std::nan(""), 0.5, 0.5};
  cpu_stub_step(s, p, d);
  CHECK(s.x[0].x == d.wall_lo);
  CHECK(s.v[0].x == 0.0);
}
