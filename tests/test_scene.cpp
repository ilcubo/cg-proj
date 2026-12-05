#include "sim/particles.hpp"
#include "sim/scene.hpp"
#include "sim/sim_params.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

using namespace ckmpm;

namespace {

uint32_t max_particles_per_cell(const ParticleState& s, double dx) {
  std::map<std::tuple<int64_t, int64_t, int64_t>, uint32_t> counts;
  uint32_t max_count = 0;
  for (const auto& pos : s.x) {
    const auto key = std::tuple{
        static_cast<int64_t>(std::floor(pos.x / dx)),
        static_cast<int64_t>(std::floor(pos.y / dx)),
        static_cast<int64_t>(std::floor(pos.z / dx)),
    };
    max_count = std::max(max_count, ++counts[key]);
  }
  return max_count;
}

void check_inside_walls(const ParticleState& s, const Derived& d) {
  REQUIRE(s.size() > 0);
  for (size_t i = 0; i < s.size(); ++i) {
    for (int axis = 0; axis < 3; ++axis) {
      REQUIRE(s.x[i][axis] >= d.wall_lo);
      REQUIRE(s.x[i][axis] <= d.wall_hi);
    }
  }
}

}  // namespace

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

TEST_CASE("make_scene: unknown name throws listing valid scenes") {
  bool caught = false;
  try {
    (void)make_scene(SimParams{}, "teapot");
  } catch (const std::invalid_argument& e) {
    caught = true;
    const std::string msg = e.what();
    for (const std::string_view name : scene_names()) {
      CHECK(msg.find(name) != std::string::npos);
    }
  }
  CHECK(caught);

  SimParams p;
  CHECK_THROWS_AS(apply_scene_params(p, "teapot"), std::invalid_argument);
}

TEST_CASE(
    "scene_names: every listed scene builds at 32^3 and 64^3 inside walls") {
  const auto names = scene_names();
  REQUIRE(names.size() >= 6);
  for (const uint32_t cells : {32U, 64U}) {
    for (const std::string_view name : names) {
      SimParams p;
      p.cells = cells;
      apply_scene_params(p, name);
      const Derived d = derive(p);
      const ParticleState s = make_scene(p, name);
      check_inside_walls(s, d);
    }
  }
}

TEST_CASE(
    "jelly: cube of side 0.25*domain with documented counts and drop "
    "velocity") {
  for (const auto& [cells, expected_n] :
       std::array<std::pair<uint32_t, size_t>, 2>{
           {{32U, 4096U}, {64U, 32768U}}}) {
    SimParams p;
    p.cells = cells;
    apply_scene_params(p, "jelly");
    CHECK_FALSE(p.pin_x.has_value());
    const Derived d = derive(p);
    const ParticleState s = make_scene(p, "jelly");
    CHECK(s.size() == expected_n);
    check_inside_walls(s, d);
    CHECK(s.v.front().y < 0.0);
  }
}

TEST_CASE(
    "cantilever and cantilever-small: pin_x set with particles on both sides") {
  for (const std::string_view name : {"cantilever", "cantilever-small"}) {
    for (const auto& [cells, expected_n] :
         std::array<std::pair<uint32_t, size_t>, 2>{
             {{32U, 2560U}, {64U, 20480U}}}) {
      SimParams p;
      p.cells = cells;
      apply_scene_params(p, name);
      REQUIRE(p.pin_x.has_value());
      const double pin_x = p.pin_x.value_or(0.0);
      const Derived d = derive(p);
      const ParticleState s = make_scene(p, name);
      CHECK(s.size() == expected_n);
      check_inside_walls(s, d);
      size_t pinned = 0;
      size_t free_count = 0;
      for (const auto& pos : s.x) {
        if (pos.x < pin_x) {
          ++pinned;
        } else {
          ++free_count;
        }
      }
      CHECK(pinned > 0);
      CHECK(free_count > 0);
    }
  }
  SimParams base;
  SimParams small;
  apply_scene_params(base, "cantilever");
  apply_scene_params(small, "cantilever-small");
  CHECK(small.E > base.E);
}

TEST_CASE(
    "uniform and clustered: exact core counts and >= 4x max occupancy ratio") {
  for (const auto& [cells, expected_n] :
       std::array<std::pair<uint32_t, size_t>, 2>{
           {{32U, 16384U}, {64U, 65536U}}}) {
    SimParams p_u;
    p_u.cells = cells;
    apply_scene_params(p_u, "uniform");
    const Derived d_u = derive(p_u);
    const ParticleState u = make_scene(p_u, "uniform");

    SimParams p_c;
    p_c.cells = cells;
    apply_scene_params(p_c, "clustered");
    const Derived d_c = derive(p_c);
    const ParticleState c = make_scene(p_c, "clustered");

    CHECK(u.size() == expected_n);
    CHECK(c.size() == expected_n);
    CHECK(u.size() == c.size());
    check_inside_walls(u, d_u);
    check_inside_walls(c, d_c);

    const uint32_t max_u = max_particles_per_cell(u, d_u.dx);
    const uint32_t max_c = max_particles_per_cell(c, d_c.dx);
    CHECK(max_u == 1U);
    CHECK(max_c >= 4U * max_u);
  }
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

TEST_CASE("jelly-wall: the jelly cube, no gravity, moving at -x into a wall") {
  for (const auto& [cells, expected_n] :
       std::array<std::pair<uint32_t, size_t>, 2>{
           {{32U, 4096U}, {64U, 32768U}}}) {
    SimParams p;
    p.cells = cells;
    apply_scene_params(p, "jelly-wall");
    CHECK(p.gravity == glm::dvec3(0.0));
    CHECK_FALSE(p.pin_x.has_value());
    const ParticleState s = make_scene(p, "jelly-wall");
    REQUIRE(s.size() == expected_n);
    check_inside_walls(s, derive(p));
    // Same positions as jelly, only the velocity differs.
    SimParams pj;
    pj.cells = cells;
    const ParticleState jelly = make_scene(pj, "jelly");
    CHECK(s.x == jelly.x);
    for (const auto& v : s.v) {
      REQUIRE(v == glm::dvec3(-2.5, 0.0, 0.0));
    }
  }
}

TEST_CASE("jelly-collide: two mirror-image jelly cubes moving at +-2.5 m/s") {
  for (const auto& [cells, expected_n] :
       std::array<std::pair<uint32_t, size_t>, 2>{
           {{32U, 8192U}, {64U, 65536U}}}) {
    SimParams p;
    p.cells = cells;
    apply_scene_params(p, "jelly-collide");
    CHECK(p.gravity == glm::dvec3(0.0));
    const ParticleState s = make_scene(p, "jelly-collide");
    REQUIRE(s.size() == expected_n);
    check_inside_walls(s, derive(p));
    // Every particle has a mirror partner about x = domain / 2 with the
    // opposite x velocity; the left cube moves +x.
    std::map<std::tuple<double, double, double>, double> vx_at;
    for (size_t i = 0; i < s.size(); ++i) {
      vx_at[{s.x[i].x, s.x[i].y, s.x[i].z}] = s.v[i].x;
      CHECK(std::abs(s.v[i].x) == 2.5);
      CHECK(s.v[i].x == (s.x[i].x < 0.5 ? 2.5 : -2.5));
    }
    for (size_t i = 0; i < s.size(); ++i) {
      const auto it = vx_at.find({p.domain - s.x[i].x, s.x[i].y, s.x[i].z});
      REQUIRE(it != vx_at.end());
      CHECK(it->second == -s.v[i].x);
    }
  }
}

TEST_CASE("apply_scene_params: other scenes keep the default gravity") {
  for (const std::string_view name : {"block", "jelly", "cantilever-small"}) {
    SimParams p;
    apply_scene_params(p, name);
    CHECK(p.gravity == SimParams{}.gravity);
  }
}
