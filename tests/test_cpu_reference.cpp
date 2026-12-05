#include "sim/cpu_reference.hpp"

#include <doctest/doctest.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <ostream>
#include <random>
#include <span>
#include <string_view>

#include "sim/metrics.hpp"
#include "sim/particles.hpp"
#include "sim/scene.hpp"
#include "sim/sim_params.hpp"

using namespace ckmpm;

namespace {

constexpr std::array<Kernel, 2> kBothKernels{
    Kernel::Quadratic,
    Kernel::Compact,
};
constexpr std::array<double, 2> kCkOffsets{0.25, -0.25};

std::string_view kernel_label(Kernel k) {
  return k == Kernel::Compact ? "ck" : "q";
}

double frobenius_norm(const glm::dmat3& m) {
  double sum = 0.0;
  for (int c = 0; c < 3; ++c) {
    sum += glm::dot(m[c], m[c]);
  }
  return std::sqrt(sum);
}

// Eigenvalues of a 3x3 real symmetric matrix via cyclic Jacobi rotations.
std::array<double, 3> symmetric_eigenvalues(const glm::dmat3& m) {
  std::array<std::array<double, 3>, 3> a{
      {
          {m[0][0], m[1][0], m[2][0]},
          {m[0][1], m[1][1], m[2][1]},
          {m[0][2], m[1][2], m[2][2]},
      },
  };
  for (int iter = 0; iter < 50; ++iter) {
    size_t p = 0;
    size_t q = 1;
    double best = std::abs(a[0][1]);
    if (const double v02 = std::abs(a[0][2]); v02 > best) {
      best = v02;
      p = 0;
      q = 2;
    }
    if (const double v12 = std::abs(a[1][2]); v12 > best) {
      best = v12;
      p = 1;
      q = 2;
    }
    if (best < 1e-15) {
      break;
    }
    const size_t r = 3 - p - q;
    const double app = a[p][p];
    const double aqq = a[q][q];
    const double apq = a[p][q];
    const double tau = (aqq - app) / (2.0 * apq);
    const double t = (tau >= 0.0 ? 1.0 : -1.0) /
                     (std::abs(tau) + std::sqrt(1.0 + (tau * tau)));
    const double c = 1.0 / std::sqrt(1.0 + (t * t));
    const double s = t * c;

    a[p][p] = app - (t * apq);
    a[q][q] = aqq + (t * apq);
    a[p][q] = 0.0;
    a[q][p] = 0.0;

    const double arp = a[p][r];
    const double arq = a[q][r];
    a[p][r] = (c * arp) - (s * arq);
    a[r][p] = a[p][r];
    a[q][r] = (s * arp) + (c * arq);
    a[r][q] = a[q][r];
  }
  std::array<double, 3> eigs{a[0][0], a[1][1], a[2][2]};
  std::ranges::sort(eigs);
  return eigs;
}

SimParams small_params(Kernel k, uint32_t cells = 12) {
  SimParams p{};
  p.cells = cells;
  p.kernel = k;
  return p;
}

ParticleState make_interior_block(const SimParams& p) {
  return make_block(p, glm::dvec3(0.4), glm::dvec3(0.58));
}

glm::dvec3 total_momentum(const ParticleState& state, double particle_mass) {
  glm::dvec3 p_sum(0.0);
  for (const glm::dvec3& v : state.v) {
    p_sum += particle_mass * v;
  }
  return p_sum;
}

}  // namespace

TEST_CASE("cpu_reference: weights partition of unity and linear reproduction") {
  CHECK(compact_k1(0.0) == doctest::Approx(1.0));
  CHECK(compact_k1(1.0) == doctest::Approx(0.0));
  CHECK(compact_k1(-0.37) == doctest::Approx(compact_k1(0.37)));
  CHECK(compact_k1(0.28) + compact_k1(1.0 - 0.28) == doctest::Approx(1.0));

  const SimParams p_q = small_params(Kernel::Quadratic, 16);
  const Derived d = derive(p_q);
  std::mt19937_64 rng(42);  // NOLINT(bugprone-random-generator-seed)
  std::uniform_real_distribution<double> dist(d.wall_lo, d.wall_hi);

  for (int sample = 0; sample < 500; ++sample) {
    const glm::dvec3 xp(dist(rng), dist(rng), dist(rng));

    // Quadratic: 27 nodes, partition of unity and linear reproduction.
    {
      const glm::ivec3 base(glm::floor((xp * d.inv_dx) - 0.5));
      const glm::dvec3 u = (xp * d.inv_dx) - glm::dvec3(base);
      const auto wx = quadratic_weights_1d(u.x);
      const auto wy = quadratic_weights_1d(u.y);
      const auto wz = quadratic_weights_1d(u.z);
      double w_sum = 0.0;
      glm::dvec3 moment(0.0);
      for (int oz = 0; oz < 3; ++oz) {
        for (int oy = 0; oy < 3; ++oy) {
          for (int ox = 0; ox < 3; ++ox) {
            const double w = wx[static_cast<std::size_t>(ox)] *
                             wy[static_cast<std::size_t>(oy)] *
                             wz[static_cast<std::size_t>(oz)];
            const glm::dvec3 d_ip =
                (glm::dvec3(base + glm::ivec3(ox, oy, oz)) * d.dx) - xp;
            w_sum += w;
            moment += w * d_ip;
          }
        }
      }
      CHECK(w_sum == doctest::Approx(1.0).epsilon(1e-14));
      CHECK(glm::length(moment) < 1e-14);
    }

    // Compact: 2 staggered grids, 8 nodes per grid.
    {
      glm::dvec3 combined_moment(0.0);
      for (size_t g = 0; g < 2; ++g) {
        const double off = kCkOffsets[g];
        const glm::ivec3 base(glm::floor((xp * d.inv_dx) - off));
        const glm::dvec3 u = (xp * d.inv_dx) - (glm::dvec3(base) + off);
        const auto wx = compact_weights_1d(u.x);
        const auto wy = compact_weights_1d(u.y);
        const auto wz = compact_weights_1d(u.z);
        double w_sum = 0.0;
        glm::dvec3 grid_moment(0.0);
        for (int oz = 0; oz < 2; ++oz) {
          for (int oy = 0; oy < 2; ++oy) {
            for (int ox = 0; ox < 2; ++ox) {
              const double w = wx[static_cast<std::size_t>(ox)] *
                               wy[static_cast<std::size_t>(oy)] *
                               wz[static_cast<std::size_t>(oz)];
              const glm::dvec3 x_i =
                  (glm::dvec3(base + glm::ivec3(ox, oy, oz)) + off) * d.dx;
              w_sum += w;
              grid_moment += w * (x_i - xp);
            }
          }
        }
        CHECK(w_sum == doctest::Approx(1.0).epsilon(1e-14));
        const glm::dvec3 expected_single_grid_moment =
            (-d.dx / (2.0 * std::numbers::pi)) *
            glm::sin(2.0 * std::numbers::pi * u);
        CHECK(glm::length(grid_moment - expected_single_grid_moment) < 1e-14);
        combined_moment += 0.5 * grid_moment;
      }
      CHECK(glm::length(combined_moment) < 1e-14);
    }
  }
}

TEST_CASE("cpu_reference: CK D_hat_p conditioning over >= 2000 positions") {
  const SimParams p = small_params(Kernel::Compact, 16);
  const Derived d = derive(p);
  std::mt19937_64 rng(1337);  // NOLINT(bugprone-random-generator-seed)
  std::uniform_real_distribution<double> dist(d.wall_lo, d.wall_hi);

  double max_cond = 0.0;
  double max_off_diag_ratio = 0.0;
  for (int i = 0; i < 2500; ++i) {
    const glm::dvec3 xp(dist(rng), dist(rng), dist(rng));
    const glm::dmat3 d_hat = 0.5 * compact_inertia_D(xp, d);
    const auto eigs = symmetric_eigenvalues(d_hat);
    REQUIRE(eigs[0] > 0.0);
    const double cond = eigs[2] / eigs[0];
    max_cond = std::max(max_cond, cond);
    CHECK(cond < 10.0);

    const double min_diag = std::min({d_hat[0][0], d_hat[1][1], d_hat[2][2]});
    const double max_off = std::max(
        {std::abs(d_hat[1][0]), std::abs(d_hat[2][0]), std::abs(d_hat[2][1])});
    max_off_diag_ratio = std::max(max_off_diag_ratio, max_off / min_diag);
  }
  CHECK(max_cond < 10.0);
  CHECK(max_off_diag_ratio > 0.1);
}

TEST_CASE("cpu_reference: CK P2G uses tau * inv(D_hat) order") {
  SimParams p = small_params(Kernel::Compact, 16);
  p.gravity = glm::dvec3(0.0);
  const Derived d = derive(p);

  ParticleState s = ParticleState::with_count(1);
  s.x[0] = glm::dvec3(5.37, 6.13, 7.21) * d.dx;
  s.v[0] = glm::dvec3(0.0);
  s.C[0] = glm::dmat3(0.0);
  s.F[0][0] = glm::dvec3(1.2, 0.15, 0.0);
  s.F[0][1] = glm::dvec3(0.0, 0.9, 0.1);
  s.F[0][2] = glm::dvec3(0.0, 0.0, 1.0);

  const glm::dmat3 F0 = s.F[0];
  const double j = glm::determinant(F0);
  const glm::dmat3 tau =
      (d.mu * ((F0 * glm::transpose(F0)) - glm::dmat3(1.0))) +
      (d.lambda * std::log(j) * glm::dmat3(1.0));
  const glm::dmat3 inv_d_hat = glm::inverse(0.5 * compact_inertia_D(s.x[0], d));
  const glm::dmat3 A_expected = -d.dt * d.particle_volume * (tau * inv_d_hat);
  const glm::dmat3 A_wrong = -d.dt * d.particle_volume * (inv_d_hat * tau);

  CpuReference ref(p);
  ref.step(s);
  const std::span<const glm::dvec4> grid = ref.grid();
  REQUIRE(grid.size() == 2 * static_cast<size_t>(d.nodes_per_grid));

  double max_order_diff = 0.0;
  for (size_t g = 0; g < 2; ++g) {
    const double off = kCkOffsets[g];
    const glm::ivec3 base(glm::floor((s.x[0] * d.inv_dx) - off));
    for (int oz = 0; oz < 2; ++oz) {
      for (int oy = 0; oy < 2; ++oy) {
        for (int ox = 0; ox < 2; ++ox) {
          const glm::ivec3 node = base + glm::ivec3(ox, oy, oz);
          const size_t idx =
              (g * d.nodes_per_grid) +
              ((((static_cast<size_t>(node.z) * d.nodes_per_axis) +
                 static_cast<size_t>(node.y)) *
                d.nodes_per_axis) +
               static_cast<size_t>(node.x));
          const glm::dvec3 x_i = (glm::dvec3(node) + off) * d.dx;
          const glm::dvec3 d_ip = x_i - s.x[0];
          const glm::dvec3 v_expected = (A_expected * d_ip) / d.particle_mass;
          const glm::dvec3 v_wrong = (A_wrong * d_ip) / d.particle_mass;
          const glm::dvec3 v_got(grid[idx]);
          CHECK(glm::length(v_got - v_expected) < 1e-12);
          max_order_diff =
              std::max(max_order_diff, glm::length(v_expected - v_wrong));
        }
      }
    }
  }
  CHECK(max_order_diff > 1e-4);
}

TEST_CASE("cpu_reference: P2G grid mass sum equals particle mass sum") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    const SimParams p = small_params(k);
    const Derived d = derive(p);
    ParticleState s = make_interior_block(p);
    CpuReference ref(p);
    ref.step(s);

    const double expected_mass =
        static_cast<double>(s.size()) * d.particle_mass;
    const std::span<const glm::dvec4> grid = ref.grid();
    REQUIRE(grid.size() == static_cast<size_t>(d.num_grids) * d.nodes_per_grid);
    for (uint32_t g = 0; g < d.num_grids; ++g) {
      double mass_sum = 0.0;
      const size_t base = static_cast<size_t>(g) * d.nodes_per_grid;
      for (size_t i = 0; i < d.nodes_per_grid; ++i) {
        mass_sum += grid[base + i].w;
      }
      const double rel_err = std::abs(mass_sum - expected_mass) / expected_mass;
      CHECK(rel_err < 1e-12);
    }
  }
}

TEST_CASE("cpu_reference: rest stays at rest") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    SimParams p = small_params(k);
    p.gravity = glm::dvec3(0.0);
    const Derived d = derive(p);
    const ParticleState s0 = make_interior_block(p);
    ParticleState s = s0;

    CpuReference ref(p);
    ref.run(s, 50);

    CHECK(s.step == 50);
    CHECK(s.time == doctest::Approx(50.0 * d.dt));
    for (size_t i = 0; i < s.size(); ++i) {
      CHECK(glm::length(s.x[i] - s0.x[i]) < 1e-12);
      CHECK(glm::length(s.v[i]) < 1e-12);
      CHECK(frobenius_norm(s.F[i] - glm::dmat3(1.0)) < 1e-12);
      CHECK(frobenius_norm(s.C[i]) < 1e-12);
    }
  }
}

TEST_CASE("cpu_reference: free fall matches analytic trajectory") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    const SimParams p = small_params(k);
    const Derived d = derive(p);
    const ParticleState s0 = make_interior_block(p);
    ParticleState s = s0;

    CpuReference ref(p);
    constexpr uint32_t kSteps = 20;
    ref.run(s, kSteps);

    const double t = s.time;
    const glm::dvec3 v_expected = p.gravity * t;
    const glm::dvec3 dx_expected = 0.5 * p.gravity * t * (t + d.dt);
    const double v_norm = glm::length(v_expected);
    const double dx_norm = glm::length(dx_expected);
    for (size_t i = 0; i < s.size(); ++i) {
      CHECK(glm::length(s.v[i] - v_expected) / v_norm < 1e-9);
      CHECK(glm::length((s.x[i] - s0.x[i]) - dx_expected) / dx_norm < 1e-9);
      CHECK(frobenius_norm(s.F[i] - glm::dmat3(1.0)) < 1e-9);
      CHECK(frobenius_norm(s.C[i]) < 1e-9);
    }
  }
}

TEST_CASE("cpu_reference: uniform translation without gravity") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    SimParams p = small_params(k);
    p.gravity = glm::dvec3(0.0);
    const Derived d = derive(p);
    ParticleState s0 = make_interior_block(p);
    // Shift off CK u=0 / Q u=0.5 planes so boundary nodes stay well above the
    // 1e-8 * m_p grid mass cutoff over 20 steps (K1 has an O(u^3) tail).
    for (glm::dvec3& x : s0.x) {
      x += glm::dvec3(0.125 * d.dx);
    }
    ParticleState s = s0;
    const glm::dvec3 v0(0.05, -0.04, 0.03);
    std::ranges::fill(s.v, v0);

    CpuReference ref(p);
    ref.run(s, 20);

    const glm::dvec3 expected_p =
        static_cast<double>(s.size()) * d.particle_mass * v0;
    CHECK(glm::length(total_momentum(s, d.particle_mass) - expected_p) < 1e-12);
    for (size_t i = 0; i < s.size(); ++i) {
      CHECK(glm::length(s.x[i] - (s0.x[i] + (v0 * s.time))) < 1e-12);
      CHECK(glm::length(s.v[i] - v0) < 1e-12);
      CHECK(frobenius_norm(s.C[i]) < 1e-12);
      CHECK(frobenius_norm(s.F[i] - glm::dmat3(1.0)) < 1e-12);
    }
  }
}

TEST_CASE("cpu_reference: momentum conservation without gravity or walls") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    SimParams p = small_params(k);
    p.gravity = glm::dvec3(0.0);
    const Derived d = derive(p);
    ParticleState s = make_interior_block(p);
    // Keep particles off CK u=0 planes so boundary-node mass stays above the
    // 1e-8 * m_p grid mass threshold.
    for (glm::dvec3& x : s.x) {
      x += glm::dvec3(0.125 * d.dx);
    }

    std::mt19937_64 rng(99);  // NOLINT(bugprone-random-generator-seed)
    std::uniform_real_distribution<double> vel_dist(-0.05, 0.05);
    for (glm::dvec3& v : s.v) {
      v = {vel_dist(rng), vel_dist(rng), vel_dist(rng)};
    }
    const glm::dvec3 p0 = total_momentum(s, d.particle_mass);
    REQUIRE(glm::length(p0) > 0.0);

    CpuReference ref(p);
    ref.run(s, 20);
    CHECK(ref.last_clamp_count() == 0);

    const glm::dvec3 p1 = total_momentum(s, d.particle_mass);
    CHECK(glm::length(p1 - p0) / glm::length(p0) < 1e-10);
  }
}

TEST_CASE("cpu_reference: elastic recovery") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    SimParams p = small_params(k);
    p.gravity = glm::dvec3(0.0);
    const Derived d = derive(p);
    ParticleState s = make_interior_block(p);
    for (glm::dmat3& f : s.F) {
      f[0][0] = 1.05;
    }

    const Energies e0 = energies(s, p, d);
    REQUIRE(e0.elastic > 0.0);

    CpuReference ref(p);
    ref.run(s, 5);
    const Energies e5 = energies(s, p, d);
    CHECK(e5.elastic < e0.elastic);
    CHECK(e5.kinetic > 0.0);

    for (uint32_t step = 5; step < 200; ++step) {
      ref.step(s);
      REQUIRE(ref.last_invalid_J_count() == 0);
      REQUIRE(ref.last_clamp_count() == 0);
      if ((step + 1) % 10 == 0) {
        const Validity val = check_validity(s);
        REQUIRE(val.finite);
        REQUIRE(val.min_det_F > 0.0);
      }
    }
  }
}

TEST_CASE("cpu_reference: block drop to floor with walls") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    const SimParams p = small_params(k, 15);
    const Derived d = derive(p);
    ParticleState s = make_scene(p, "block");
    const double expected_mass =
        static_cast<double>(s.size()) * d.particle_mass;

    double min_y_initial = s.x[0].y;
    for (const glm::dvec3& x : s.x) {
      min_y_initial = std::min(min_y_initial, x.y);
    }

    CpuReference ref(p);
    uint64_t total_clamps = 0;
    for (uint32_t step = 0; step < 400; ++step) {
      ref.step(s);
      total_clamps += ref.last_clamp_count();
    }

    const Validity val = check_validity(s);
    CHECK(val.finite);
    CHECK(val.min_det_F > 0.0);
    CHECK(ref.last_invalid_J_count() == 0);
    CHECK(total_clamps == 0);

    const std::span<const glm::dvec4> grid = ref.grid();
    for (uint32_t g = 0; g < d.num_grids; ++g) {
      double mass_sum = 0.0;
      const size_t base = static_cast<size_t>(g) * d.nodes_per_grid;
      for (size_t i = 0; i < d.nodes_per_grid; ++i) {
        mass_sum += grid[base + i].w;
      }
      CHECK(std::abs(mass_sum - expected_mass) / expected_mass < 1e-10);
    }

    double min_y_final = s.x[0].y;
    for (const glm::dvec3& x : s.x) {
      min_y_final = std::min(min_y_final, x.y);
      for (int axis = 0; axis < 3; ++axis) {
        CHECK(x[axis] >= d.wall_lo - d.dx);
        CHECK(x[axis] <= d.wall_hi + d.dx);
      }
    }
    CHECK(min_y_final < min_y_initial);
  }
}

TEST_CASE("cpu_reference: slip walls constrain nodes on wall_lo and wall_hi") {
  SimParams p = small_params(Kernel::Quadratic, 15);
  p.gravity = glm::dvec3(0.0);
  const Derived d = derive(p);
  const size_t nx = d.nodes_per_axis;

  // Particle near y = wall_lo = 3 * dx moving downward: node j = 3 lies on
  // wall_lo and must have v_y >= 0 after grid update.
  {
    ParticleState s = ParticleState::with_count(1);
    s.x[0] = glm::dvec3(7.5, 3.25, 7.5) * d.dx;
    s.v[0] = glm::dvec3(0.0, -2.0, 0.0);
    CpuReference ref(p);
    ref.step(s);
    const auto grid = ref.grid();
    const size_t idx = (((7U * nx) + 3U) * nx) + 7U;
    CHECK(grid[idx].w > 0.0);
    CHECK(grid[idx].y >= 0.0);
  }

  // Symmetric check at upper wall: node j = cells - 3 = 12 lies on wall_hi and
  // must have v_y <= 0 after grid update.
  {
    ParticleState s = ParticleState::with_count(1);
    s.x[0] = glm::dvec3(7.5, 11.75, 7.5) * d.dx;
    s.v[0] = glm::dvec3(0.0, 2.0, 0.0);
    CpuReference ref(p);
    ref.step(s);
    const auto grid = ref.grid();
    const size_t idx = (((7U * nx) + 12U) * nx) + 7U;
    CHECK(grid[idx].w > 0.0);
    CHECK(grid[idx].y <= 0.0);
  }
}

TEST_CASE(
    "cpu_reference: G2P safety clamp uses [dx, L-dx], zeroes velocity, and "
    "counts once per particle") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    SimParams p = small_params(k, 16);
    p.gravity = glm::dvec3(0.0);
    const Derived d = derive(p);
    const double safe_lo = d.dx;
    const double safe_hi = p.domain - d.dx;

    // NaN position is clamped to safe_lo with zeroed velocity component.
    {
      ParticleState s = ParticleState::with_count(1);
      s.x[0] = {std::nan(""), 0.5, 0.5};
      s.v[0] = {-1.0, 0.0, 0.0};
      CpuReference ref(p);
      ref.step(s);
      CHECK(s.x[0].x == doctest::Approx(safe_lo));
      CHECK(s.v[0].x == 0.0);
      CHECK(ref.last_clamp_count() == 1);
    }

    // Particle outside safe_hi moving slowly inward keeps non-zero velocity on
    // the grid (not blocked by the slip wall) yet still ends outside safe_hi on
    // two axes: safety clamp must clamp both axes, zero both velocity
    // components, and count once (per particle).
    {
      ParticleState s = ParticleState::with_count(1);
      s.x[0] = {p.domain - (0.25 * d.dx), p.domain - (0.25 * d.dx), 0.5};
      s.v[0] = {-0.05, -0.05, 0.0};
      CpuReference ref(p);
      ref.step(s);
      CHECK(s.x[0].x == doctest::Approx(safe_hi));
      CHECK(s.x[0].y == doctest::Approx(safe_hi));
      CHECK(s.v[0].x == 0.0);
      CHECK(s.v[0].y == 0.0);
      CHECK(ref.last_clamp_count() == 1);
    }
  }
}

TEST_CASE("cpu_reference: pinned region stays at rest under gravity") {
  for (const Kernel k : kBothKernels) {
    CAPTURE(kernel_label(k));
    SimParams p = small_params(k);
    p.pin_x = 0.5;
    const ParticleState s0 =
        make_block(p, glm::dvec3(0.25, 0.4, 0.4), glm::dvec3(0.33, 0.58, 0.58));
    ParticleState s = s0;

    CpuReference ref(p);
    ref.run(s, 30);

    for (size_t i = 0; i < s.size(); ++i) {
      CHECK(glm::length(s.x[i] - s0.x[i]) < 1e-12);
      CHECK(glm::length(s.v[i]) < 1e-12);
      CHECK(frobenius_norm(s.F[i] - glm::dmat3(1.0)) < 1e-12);
    }

    // Unpinned block strictly right of pin_x falls under gravity.
    const ParticleState free0 =
        make_block(p, glm::dvec3(0.66, 0.4, 0.4), glm::dvec3(0.75, 0.58, 0.58));
    ParticleState free_s = free0;
    ref.run(free_s, 10);
    CHECK(free_s.v[0].y < -0.01);
    CHECK(free_s.x[0].y < free0.x[0].y);
  }
}
