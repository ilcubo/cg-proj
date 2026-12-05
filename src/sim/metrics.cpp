#include "sim/metrics.hpp"

#include <glm/glm.hpp>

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
  Validity result{.finite = true,
                  .min_det_F = std::numeric_limits<double>::infinity()};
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

}  // namespace ckmpm
