#include "sim/scene.hpp"

#include <array>
#include <cmath>
#include <format>
#include <stdexcept>
#include <string>

namespace ckmpm {

namespace {

constexpr uint32_t kBlockPpc = 8;
constexpr std::array<double, 2> kOffsets{0.25, 0.75};

// Cells [first, last) on one axis whose lower corner i * dx is in [lo, hi).
std::pair<uint32_t, uint32_t> cell_range(double lo, double hi, double dx,
                                         uint32_t cells) {
  uint32_t first = cells;
  uint32_t last = 0;
  for (uint32_t i = 0; i < cells; ++i) {
    const double corner = i * dx;
    if (corner >= lo && corner < hi) {
      first = std::min(first, i);
      last = i + 1;
    }
  }
  return first < last ? std::pair{first, last} : std::pair{0U, 0U};
}

}  // namespace

ParticleState make_block(const SimParams& params, glm::dvec3 lo,
                         glm::dvec3 hi) {
  if (params.ppc != kBlockPpc) {
    throw std::invalid_argument(std::format(
        "make_block: ppc must be {}, got {}", kBlockPpc, params.ppc));
  }
  const Derived d = derive(params);
  for (int axis = 0; axis < 3; ++axis) {
    if (!(lo[axis] >= d.wall_lo) || !(hi[axis] <= d.wall_hi)) {
      throw std::invalid_argument(std::format(
          "make_block: box [{}, {}] on axis {} is outside the walls [{}, {}]",
          lo[axis], hi[axis], axis, d.wall_lo, d.wall_hi));
    }
  }
  const auto [x0, x1] = cell_range(lo.x, hi.x, d.dx, params.cells);
  const auto [y0, y1] = cell_range(lo.y, hi.y, d.dx, params.cells);
  const auto [z0, z1] = cell_range(lo.z, hi.z, d.dx, params.cells);

  ParticleState s;
  const size_t n =
      static_cast<size_t>(x1 - x0) * (y1 - y0) * (z1 - z0) * kBlockPpc;
  s = ParticleState::with_count(n);
  size_t p = 0;
  for (uint32_t i = x0; i < x1; ++i) {
    for (uint32_t j = y0; j < y1; ++j) {
      for (uint32_t k = z0; k < z1; ++k) {
        for (const double ox : kOffsets) {
          for (const double oy : kOffsets) {
            for (const double oz : kOffsets) {
              s.x[p++] = glm::dvec3(i + ox, j + oy, k + oz) * d.dx;
            }
          }
        }
      }
    }
  }
  return s;
}

ParticleState make_scene(const SimParams& params, std::string_view name) {
  if (name == "block") {
    return make_block(params, glm::dvec3(0.35, 0.5, 0.35) * params.domain,
                      glm::dvec3(0.65, 0.8, 0.65) * params.domain);
  }
  throw std::invalid_argument(
      std::format("unknown scene '{}' (known: block)", name));
}

}  // namespace ckmpm
