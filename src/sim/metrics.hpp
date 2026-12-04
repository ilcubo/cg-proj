#pragma once

#include "sim/particles.hpp"

namespace ckmpm {

// Accuracy of `test` against a reference (spec section 8).
struct Errors {
  double pos_rmse_norm;  // sqrt(mean |dx|^2) / domain
  double vel_rel_l2;     // |dv|_2 / max(|v_ref|_2, 1e-6 sqrt(n))
  double F_rel_fro;      // |dF|_F / |F_ref|_F
};

// Throws std::invalid_argument if the particle counts differ. Two empty states
// compare as zero error.
Errors compare(const ParticleState& test, const ParticleState& ref,
               double domain);

// Validity of one state: no NaN/Inf anywhere, and the smallest det F (ignoring
// NaN entries; +inf for no particles).
struct Validity {
  bool finite;
  double min_det_F;
};

Validity check_validity(const ParticleState& state);

// Spec section 8: position RMSE <= 1e-3 (normalized), velocity L2 <= 1e-2,
// F Frobenius <= 1e-2.
inline constexpr Errors kTolerance{
    .pos_rmse_norm = 1e-3, .vel_rel_l2 = 1e-2, .F_rel_fro = 1e-2};

// True iff every error is <= its tolerance; false if any is NaN.
bool within(const Errors& errors, const Errors& tolerance);

}  // namespace ckmpm
