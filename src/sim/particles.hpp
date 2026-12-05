#pragma once

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace ckmpm {

// CPU-side particle state, FP64 (the reference precision). x, v: position and
// velocity; F: deformation gradient; C: affine velocity matrix (matrices are
// column-major, as in glm).
struct ParticleState {
  std::vector<glm::dvec3> x, v;
  std::vector<glm::dmat3> F, C;
  uint64_t step = 0;
  double time = 0.0;

  [[nodiscard]] size_t size() const { return x.size(); }

  // n particles at the origin: v = 0, F = identity, C = 0.
  static ParticleState with_count(size_t n) {
    ParticleState s;
    s.x.assign(n, glm::dvec3(0.0));
    s.v.assign(n, glm::dvec3(0.0));
    s.F.assign(n, glm::dmat3(1.0));
    s.C.assign(n, glm::dmat3(0.0));
    return s;
  }
};

}  // namespace ckmpm
