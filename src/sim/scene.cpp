#include "sim/scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace ckmpm {

namespace {

constexpr uint32_t kBlockPpc = 8;
constexpr std::array<double, 2> kOffsets{0.25, 0.75};

constexpr uint32_t kClusterLattice = 4;
constexpr uint32_t kClusterPpc =
    kClusterLattice * kClusterLattice * kClusterLattice;  // 64 particles/cell
constexpr std::array<double, kClusterLattice> kClusterOffsets{0.125, 0.375,
                                                              0.625, 0.875};

constexpr uint32_t kWallCells = 3;
constexpr double kJellyInitVy = -1.0;  // m/s downward impact velocity
// jelly-wall / jelly-collide: the jelly drop's floor impact speed
// (sqrt(1 + 2 g 0.28 m) = 2.55 m/s), rounded; no gravity.
constexpr double kImpactSpeed = 2.5;         // m/s
constexpr double kCantileverPinFrac = 0.25;  // pin_x = 0.25 * domain
constexpr double kCantileverSmallE = 5.0e6;  // Pa (50x stiffer for small delta)

constexpr std::array<std::string_view, 8> kSceneNames{
    "block",   "jelly",     "cantilever", "cantilever-small",
    "uniform", "clustered", "jelly-wall", "jelly-collide",
};

std::string unknown_scene_message(std::string_view name) {
  std::string known;
  for (size_t i = 0; i < kSceneNames.size(); ++i) {
    if (i != 0) {
      known += ", ";
    }
    known += kSceneNames[i];
  }
  return std::format("unknown scene '{}' (known: {})", name, known);
}

// Cells [first, last) on one axis whose lower corner i * dx is in [lo, hi).
std::pair<uint32_t, uint32_t> cell_range(double lo, double hi, double dx,
                                         uint32_t cells) {
  uint32_t first = cells;
  uint32_t last = 0;
  for (uint32_t i = 0; i < cells; ++i) {
    const double corner = static_cast<double>(i) * dx;
    if (corner >= lo && corner < hi) {
      first = std::min(first, i);
      last = i + 1;
    }
  }
  return first < last ? std::pair{first, last} : std::pair{0U, 0U};
}

// Target particle count for the scheduling probes: 2 * cells^2 * ppc.
// At default ppc = 8 this gives 16,384 on 32^3, 65,536 on 64^3, and
// 262,144 on 128^3 (matching the spec's core and stretch sizes).
size_t probe_particle_count(const SimParams& params) {
  const auto c = static_cast<size_t>(params.cells);
  return 2U * c * c * static_cast<size_t>(params.ppc);
}

uint32_t interior_cells_per_axis(const SimParams& params) {
  if (params.cells <= 2U * kWallCells) {
    throw std::invalid_argument(
        std::format("probe scene requires cells > {}, got {}", 2U * kWallCells,
                    params.cells));
  }
  return params.cells - (2U * kWallCells);
}

ParticleState make_uniform_probe(const SimParams& params) {
  const Derived d = derive(params);
  const uint32_t interior = interior_cells_per_axis(params);
  const auto ic = static_cast<uint64_t>(interior);
  const uint64_t total_interior = ic * ic * ic;
  const size_t n = probe_particle_count(params);
  if (static_cast<uint64_t>(n) > total_interior) {
    throw std::invalid_argument(std::format(
        "uniform probe: need {} cells for 1 particle/cell, only {} interior "
        "cells available at cells={}",
        n, total_interior, params.cells));
  }

  ParticleState s = ParticleState::with_count(n);
  for (size_t p = 0; p < n; ++p) {
    // Strictly increasing cell index across the full interior volume.
    const uint64_t cell =
        (static_cast<uint64_t>(p) * total_interior) / static_cast<uint64_t>(n);
    const auto k = static_cast<uint32_t>(cell % ic);
    const auto j = static_cast<uint32_t>((cell / ic) % ic);
    const auto i = static_cast<uint32_t>(cell / (ic * ic));
    s.x[p] = glm::dvec3(static_cast<double>(i + kWallCells) + 0.5,
                        static_cast<double>(j + kWallCells) + 0.5,
                        static_cast<double>(k + kWallCells) + 0.5) *
             d.dx;
  }
  return s;
}

ParticleState make_clustered_probe(const SimParams& params) {
  const Derived d = derive(params);
  const uint32_t interior = interior_cells_per_axis(params);
  const size_t n = probe_particle_count(params);
  const size_t total_cells = (n + kClusterPpc - 1U) / kClusterPpc;

  // Four well-separated clump centres inside [wall_lo, wall_hi]^3.
  constexpr std::array<glm::dvec3, 4> kCenters{{
      {0.25, 0.35, 0.25},
      {0.75, 0.35, 0.75},
      {0.25, 0.65, 0.75},
      {0.75, 0.65, 0.25},
  }};

  ParticleState s = ParticleState::with_count(n);
  size_t p = 0;
  const uint32_t lo_cell = kWallCells;
  const uint32_t hi_cell = params.cells - kWallCells;

  for (size_t q = 0; q < kCenters.size() && p < n; ++q) {
    const size_t clump_cells =
        (total_cells / kCenters.size()) +
        (q < (total_cells % kCenters.size()) ? size_t{1} : size_t{0});
    if (clump_cells == 0) {
      continue;
    }
    const auto side = static_cast<uint32_t>(
        std::ceil(std::cbrt(static_cast<double>(clump_cells))));
    if (side > interior) {
      throw std::invalid_argument(
          std::format("clustered probe: clump side {} exceeds interior {}",
                      side, interior));
    }
    auto clump_start = [&](double frac) -> uint32_t {
      const auto center = static_cast<int64_t>(
          std::lround(frac * static_cast<double>(params.cells)));
      const int64_t raw = center - static_cast<int64_t>(side / 2U);
      const int64_t clamped = std::clamp(raw, static_cast<int64_t>(lo_cell),
                                         static_cast<int64_t>(hi_cell - side));
      return static_cast<uint32_t>(clamped);
    };
    const uint32_t x0 = clump_start(kCenters[q].x);
    const uint32_t y0 = clump_start(kCenters[q].y);
    const uint32_t z0 = clump_start(kCenters[q].z);

    size_t filled_cells = 0;
    for (uint32_t di = 0; di < side && filled_cells < clump_cells && p < n;
         ++di) {
      for (uint32_t dj = 0; dj < side && filled_cells < clump_cells && p < n;
           ++dj) {
        for (uint32_t dk = 0; dk < side && filled_cells < clump_cells && p < n;
             ++dk) {
          const uint32_t ci = x0 + di;
          const uint32_t cj = y0 + dj;
          const uint32_t ck = z0 + dk;
          for (const double ox : kClusterOffsets) {
            for (const double oy : kClusterOffsets) {
              for (const double oz : kClusterOffsets) {
                if (p < n) {
                  s.x[p++] = glm::dvec3(static_cast<double>(ci) + ox,
                                        static_cast<double>(cj) + oy,
                                        static_cast<double>(ck) + oz) *
                             d.dx;
                }
              }
            }
          }
          ++filled_cells;
        }
      }
    }
  }
  return s;
}

}  // namespace

std::span<const std::string_view> scene_names() { return kSceneNames; }

void apply_scene_params(SimParams& params, std::string_view name) {
  if (name == "block" || name == "jelly" || name == "uniform" ||
      name == "clustered") {
    params.pin_x.reset();
    return;
  }
  if (name == "jelly-wall" || name == "jelly-collide") {
    params.pin_x.reset();
    params.gravity = glm::dvec3(0.0);
    return;
  }
  if (name == "cantilever") {
    params.pin_x = kCantileverPinFrac * params.domain;
    return;
  }
  if (name == "cantilever-small") {
    params.pin_x = kCantileverPinFrac * params.domain;
    params.E = kCantileverSmallE;
    return;
  }
  throw std::invalid_argument(unknown_scene_message(name));
}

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
              s.x[p++] = glm::dvec3(static_cast<double>(i) + ox,
                                    static_cast<double>(j) + oy,
                                    static_cast<double>(k) + oz) *
                         d.dx;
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
  if (name == "jelly") {
    ParticleState s =
        make_block(params, glm::dvec3(0.375, 0.375, 0.375) * params.domain,
                   glm::dvec3(0.625, 0.625, 0.625) * params.domain);
    std::ranges::fill(s.v, glm::dvec3(0.0, kJellyInitVy, 0.0));
    return s;
  }
  if (name == "jelly-wall") {
    ParticleState s =
        make_block(params, glm::dvec3(0.375, 0.375, 0.375) * params.domain,
                   glm::dvec3(0.625, 0.625, 0.625) * params.domain);
    std::ranges::fill(s.v, glm::dvec3(-kImpactSpeed, 0.0, 0.0));
    return s;
  }
  if (name == "jelly-collide") {
    // Two jelly cubes, mirror images about x = domain / 2, closing at
    // 2 * kImpactSpeed: by symmetry each hits a frictionless plane at
    // kImpactSpeed, the same impact as jelly-wall without a grid wall.
    ParticleState left =
        make_block(params, glm::dvec3(0.125, 0.375, 0.375) * params.domain,
                   glm::dvec3(0.375, 0.625, 0.625) * params.domain);
    const ParticleState right =
        make_block(params, glm::dvec3(0.625, 0.375, 0.375) * params.domain,
                   glm::dvec3(0.875, 0.625, 0.625) * params.domain);
    std::ranges::fill(left.v, glm::dvec3(kImpactSpeed, 0.0, 0.0));
    left.x.insert(left.x.end(), right.x.begin(), right.x.end());
    left.F.insert(left.F.end(), right.F.begin(), right.F.end());
    left.C.insert(left.C.end(), right.C.begin(), right.C.end());
    left.v.resize(left.x.size(), glm::dvec3(-kImpactSpeed, 0.0, 0.0));
    return left;
  }
  if (name == "cantilever" || name == "cantilever-small") {
    return make_block(params, glm::dvec3(0.125, 0.4375, 0.4375) * params.domain,
                      glm::dvec3(0.75, 0.5625, 0.5625) * params.domain);
  }
  if (name == "uniform") {
    return make_uniform_probe(params);
  }
  if (name == "clustered") {
    return make_clustered_probe(params);
  }
  throw std::invalid_argument(unknown_scene_message(name));
}

}  // namespace ckmpm
