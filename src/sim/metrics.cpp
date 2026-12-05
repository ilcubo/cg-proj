#include "sim/metrics.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace ckmpm {

namespace {

double frobenius_sq(const glm::dmat3& m) {
  double sum = 0.0;
  for (int c = 0; c < 3; ++c) {
    sum += glm::dot(m[c], m[c]);
  }
  return sum;
}

bool finite(const glm::dvec3& v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool finite(const glm::dmat3& m) {
  return finite(m[0]) && finite(m[1]) && finite(m[2]);
}

}  // namespace

Errors compare(const ParticleState& test, const ParticleState& ref,
               double domain, double velocity_scale) {
  if (test.size() != ref.size()) {
    throw std::invalid_argument("compare: particle counts differ");
  }
  const size_t n = ref.size();
  if (n == 0) {
    return {.pos_rmse_norm = 0.0, .vel_rel_l2 = 0.0, .F_rel_fro = 0.0};
  }
  double dx2 = 0.0;
  double dv2 = 0.0;
  double v_ref2 = 0.0;
  double dF2 = 0.0;
  double F_ref2 = 0.0;
  for (size_t p = 0; p < n; ++p) {
    const glm::dvec3 dx = test.x[p] - ref.x[p];
    const glm::dvec3 dv = test.v[p] - ref.v[p];
    dx2 += glm::dot(dx, dx);
    dv2 += glm::dot(dv, dv);
    v_ref2 += glm::dot(ref.v[p], ref.v[p]);
    dF2 += frobenius_sq(test.F[p] - ref.F[p]);
    F_ref2 += frobenius_sq(ref.F[p]);
  }
  const auto count = static_cast<double>(n);
  Errors e{};
  e.pos_rmse_norm = std::sqrt(dx2 / count) / domain;
  e.vel_rel_l2 = std::sqrt(dv2) /
                 std::max(std::sqrt(v_ref2), velocity_scale * std::sqrt(count));
  if (F_ref2 > 0.0) {
    e.F_rel_fro = std::sqrt(dF2 / F_ref2);
  } else {
    e.F_rel_fro = dF2 > 0.0 ? std::numeric_limits<double>::infinity() : 0.0;
  }
  return e;
}

double velocity_scale(const SimParams& params, const Derived& derived) {
  return glm::length(params.gravity) * derived.dt;
}

Validity check_validity(const ParticleState& state) {
  Validity result{
      .finite = true,
      .min_det_F = std::numeric_limits<double>::infinity(),
  };
  for (size_t p = 0; p < state.size(); ++p) {
    if (!finite(state.x[p]) || !finite(state.v[p]) || !finite(state.F[p]) ||
        !finite(state.C[p])) {
      result.finite = false;
    }
    result.min_det_F =
        std::fmin(result.min_det_F, glm::determinant(state.F[p]));
  }
  return result;
}

bool within(const Errors& errors, const Errors& tolerance) {
  return errors.pos_rmse_norm <= tolerance.pos_rmse_norm &&
         errors.vel_rel_l2 <= tolerance.vel_rel_l2 &&
         errors.F_rel_fro <= tolerance.F_rel_fro;
}

Energies energies(const ParticleState& state, const SimParams& params,
                  const Derived& derived) {
  const size_t n = state.size();
  if (state.v.size() != n || state.F.size() != n) {
    throw std::invalid_argument("energies: particle array sizes differ");
  }
  double kinetic = 0.0;
  double elastic = 0.0;
  double gravitational = 0.0;
  for (size_t p = 0; p < n; ++p) {
    kinetic += 0.5 * derived.particle_mass * glm::dot(state.v[p], state.v[p]);
    const double j = glm::determinant(state.F[p]);
    if (j > 0.0 && std::isfinite(j)) {
      const double ln_j = std::log(j);
      const double psi = (0.5 * derived.mu * (frobenius_sq(state.F[p]) - 3.0)) -
                         (derived.mu * ln_j) +
                         (0.5 * derived.lambda * ln_j * ln_j);
      elastic += psi * derived.particle_volume;
    } else {
      elastic += std::numeric_limits<double>::quiet_NaN();
    }
    gravitational +=
        -derived.particle_mass * glm::dot(params.gravity, state.x[p]);
  }
  return {
      .kinetic = kinetic,
      .elastic = elastic,
      .gravitational = gravitational,
      .total = kinetic + elastic + gravitational,
  };
}

std::vector<uint32_t> tip_layer(const ParticleState& initial, double dx) {
  std::vector<uint32_t> tip;
  if (initial.size() == 0) {
    return tip;
  }
  double max_x = -std::numeric_limits<double>::infinity();
  for (const auto& x : initial.x) {
    max_x = std::max(max_x, x.x);
  }
  for (size_t i = 0; i < initial.size(); ++i) {
    if (initial.x[i].x >= max_x - (0.5 * dx)) {
      tip.push_back(static_cast<uint32_t>(i));
    }
  }
  return tip;
}

double mean_dy(const ParticleState& state, const ParticleState& initial,
               std::span<const uint32_t> indices) {
  if (indices.empty()) {
    return 0.0;
  }
  double sum = 0.0;
  for (const uint32_t i : indices) {
    sum += state.x.at(i).y - initial.x.at(i).y;
  }
  return sum / static_cast<double>(indices.size());
}

double min_wall_gap(const ParticleState& state, const Derived& derived) {
  double gap = std::numeric_limits<double>::infinity();
  for (const auto& x : state.x) {
    for (int a = 0; a < 3; ++a) {
      gap = std::min({gap, x[a] - derived.wall_lo, derived.wall_hi - x[a]});
    }
  }
  return gap;
}

double grid_mass_rel_err(std::span<const glm::vec4> grid, uint32_t num_grids,
                         uint32_t nodes_per_grid, double total_mass) {
  if (grid.size() != static_cast<size_t>(num_grids) * nodes_per_grid) {
    throw std::invalid_argument("grid_mass_rel_err: grid size mismatch");
  }
  double worst = 0.0;
  for (uint32_t g = 0; g < num_grids; ++g) {
    double mass = 0.0;
    for (const glm::vec4& node : grid.subspan(
             static_cast<size_t>(g) * nodes_per_grid, nodes_per_grid)) {
      mass += static_cast<double>(node.w);
    }
    worst = std::max(worst, std::abs(mass - total_mass) / total_mass);
  }
  return worst;
}

}  // namespace ckmpm
