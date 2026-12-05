#include "sim/cpu_reference.hpp"

#include <glm/glm.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <stdexcept>

namespace ckmpm {

namespace {

// Stencil loops count with int (offsets feed signed grid maths); array
// indexing wants size_t, so convert once here (-Wsign-conversion on Clang).
constexpr std::size_t at(int i) { return static_cast<std::size_t>(i); }

constexpr std::array<double, 2> kCkOffsets{0.25, -0.25};
constexpr double kGridMassEpsilon = 1e-8;

glm::ivec3 clamp_base_node(const glm::dvec3& raw, int max_base) {
  glm::ivec3 out(0);
  const auto limit = static_cast<double>(max_base);
  for (int a = 0; a < 3; ++a) {
    if (!(raw[a] >= 0.0)) {
      out[a] = 0;
    } else if (!(raw[a] <= limit)) {
      out[a] = max_base;
    } else {
      out[a] = static_cast<int>(raw[a]);
    }
  }
  return out;
}

struct QuadraticStencil {
  glm::ivec3 base;
  glm::dvec3 u;
  std::array<double, 3> wx;
  std::array<double, 3> wy;
  std::array<double, 3> wz;
};

QuadraticStencil make_quadratic_stencil(const glm::dvec3& x_p,
                                        const Derived& d) {
  const int max_base = static_cast<int>(d.nodes_per_axis) - 3;
  const glm::ivec3 base =
      clamp_base_node(glm::floor((x_p * d.inv_dx) - 0.5), max_base);
  const glm::dvec3 u = (x_p * d.inv_dx) - glm::dvec3(base);
  return {
      .base = base,
      .u = u,
      .wx = quadratic_weights_1d(u.x),
      .wy = quadratic_weights_1d(u.y),
      .wz = quadratic_weights_1d(u.z),
  };
}

struct CompactGridStencil {
  glm::ivec3 base;
  glm::dvec3 u;
  std::array<double, 2> wx;
  std::array<double, 2> wy;
  std::array<double, 2> wz;
};

std::array<CompactGridStencil, 2> make_compact_stencils(const glm::dvec3& x_p,
                                                        const Derived& d) {
  const int max_base = static_cast<int>(d.nodes_per_axis) - 2;
  std::array<CompactGridStencil, 2> out{};
  for (size_t g = 0; g < 2; ++g) {
    const double off = kCkOffsets[g];
    const glm::ivec3 base =
        clamp_base_node(glm::floor((x_p * d.inv_dx) - off), max_base);
    const glm::dvec3 u = (x_p * d.inv_dx) - (glm::dvec3(base) + off);
    out[g] = {
        .base = base,
        .u = u,
        .wx = compact_weights_1d(u.x),
        .wy = compact_weights_1d(u.y),
        .wz = compact_weights_1d(u.z),
    };
  }
  return out;
}

glm::dmat3 kirchhoff_stress(const glm::dmat3& F, const Derived& d,
                            uint64_t& invalid_j_count) {
  const double j = glm::determinant(F);
  if (!(j > 0.0) || !std::isfinite(j)) {
    ++invalid_j_count;
    return {0.0};
  }
  return (d.mu * ((F * glm::transpose(F)) - glm::dmat3(1.0))) +
         ((d.lambda * std::log(j)) * glm::dmat3(1.0));
}

}  // namespace

std::array<double, 3> quadratic_weights_1d(double u) {
  const double a = 1.5 - u;
  const double b = u - 1.0;
  const double c = u - 0.5;
  return {0.5 * a * a, 0.75 - (b * b), 0.5 * c * c};
}

double compact_k1(double r) {
  const double a = std::abs(r);
  if (a >= 1.0) {
    return 0.0;
  }
  constexpr double kTwoPi = 2.0 * std::numbers::pi;
  return 1.0 - a + (std::sin(kTwoPi * a) / kTwoPi);
}

std::array<double, 2> compact_weights_1d(double u) {
  const double w0 = compact_k1(u);
  return {w0, 1.0 - w0};
}

glm::dmat3 compact_inertia_D(glm::dvec3 x_p, const Derived& derived) {
  const auto stencils = make_compact_stencils(x_p, derived);
  const double dx = derived.dx;
  glm::dmat3 D(0.0);
  for (size_t g = 0; g < 2; ++g) {
    const CompactGridStencil& st = stencils[g];
    for (int oz = 0; oz < 2; ++oz) {
      const double dz = (static_cast<double>(oz) - st.u.z) * dx;
      for (int oy = 0; oy < 2; ++oy) {
        const double dy = (static_cast<double>(oy) - st.u.y) * dx;
        const double wyz = st.wy[at(oy)] * st.wz[at(oz)];
        for (int ox = 0; ox < 2; ++ox) {
          const double w = st.wx[at(ox)] * wyz;
          const glm::dvec3 d_ip((static_cast<double>(ox) - st.u.x) * dx, dy,
                                dz);
          D += w * glm::outerProduct(d_ip, d_ip);
        }
      }
    }
  }
  return D;
}

CpuReference::CpuReference(const SimParams& params)
    : params_(params), derived_(derive(params)) {
  if (params.kernel == Kernel::Quadratic && derived_.nodes_per_axis < 3) {
    throw std::invalid_argument(
        "CpuReference: quadratic kernel requires nodes_per_axis >= 3");
  }
  grid_.assign(
      static_cast<size_t>(derived_.num_grids) * derived_.nodes_per_grid,
      glm::dvec4(0.0));
}

void CpuReference::step(ParticleState& state) {
  const size_t n_particles = state.size();
  if (state.v.size() != n_particles || state.F.size() != n_particles ||
      state.C.size() != n_particles) {
    throw std::invalid_argument(
        "CpuReference::step: particle array sizes differ");
  }

  std::ranges::fill(grid_, glm::dvec4(0.0));
  last_clamp_count_ = 0;
  last_invalid_J_count_ = 0;

  const double dt = derived_.dt;
  const double dx = derived_.dx;
  const double inv_dx = derived_.inv_dx;
  const double m_p = derived_.particle_mass;
  const double V_p0 = derived_.particle_volume;
  const bool compact = params_.kernel == Kernel::Compact;
  const size_t nx = derived_.nodes_per_axis;
  const size_t n_grid = derived_.nodes_per_grid;

  // 1. Material + P2G
  for (size_t p = 0; p < n_particles; ++p) {
    const glm::dvec3 x_p = state.x[p];
    const glm::dvec3 mv_p = m_p * state.v[p];
    const glm::dmat3 tau =
        kirchhoff_stress(state.F[p], derived_, last_invalid_J_count_);

    if (!compact) {
      const QuadraticStencil st = make_quadratic_stencil(x_p, derived_);
      const glm::dmat3 A =
          (m_p * state.C[p]) - (dt * V_p0 * (4.0 * inv_dx * inv_dx) * tau);
      const auto bx = static_cast<size_t>(st.base.x);
      const auto by = static_cast<size_t>(st.base.y);
      const auto bz = static_cast<size_t>(st.base.z);
      for (int oz = 0; oz < 3; ++oz) {
        const double dz = (static_cast<double>(oz) - st.u.z) * dx;
        const size_t z_off = (bz + static_cast<size_t>(oz)) * nx;
        for (int oy = 0; oy < 3; ++oy) {
          const double dy = (static_cast<double>(oy) - st.u.y) * dx;
          const double wyz = st.wy[at(oy)] * st.wz[at(oz)];
          const size_t yz_off =
              ((z_off + by + static_cast<size_t>(oy)) * nx) + bx;
          for (int ox = 0; ox < 3; ++ox) {
            const double w = st.wx[at(ox)] * wyz;
            const glm::dvec3 d_ip((static_cast<double>(ox) - st.u.x) * dx, dy,
                                  dz);
            grid_[yz_off + static_cast<size_t>(ox)] +=
                glm::dvec4(w * (mv_p + (A * d_ip)), w * m_p);
          }
        }
      }
    } else {
      const auto stencils = make_compact_stencils(x_p, derived_);
      glm::dmat3 D_p(0.0);
      for (size_t g = 0; g < 2; ++g) {
        const CompactGridStencil& st = stencils[g];
        for (int oz = 0; oz < 2; ++oz) {
          const double dz = (static_cast<double>(oz) - st.u.z) * dx;
          for (int oy = 0; oy < 2; ++oy) {
            const double dy = (static_cast<double>(oy) - st.u.y) * dx;
            const double wyz = st.wy[at(oy)] * st.wz[at(oz)];
            for (int ox = 0; ox < 2; ++ox) {
              const double w = st.wx[at(ox)] * wyz;
              const glm::dvec3 d_ip((static_cast<double>(ox) - st.u.x) * dx, dy,
                                    dz);
              D_p += w * glm::outerProduct(d_ip, d_ip);
            }
          }
        }
      }
      const glm::dmat3 D_hat = 0.5 * D_p;
      const glm::dmat3 inv_D_hat = glm::inverse(D_hat);
      const glm::dmat3 A = (m_p * state.C[p]) - (dt * V_p0 * (tau * inv_D_hat));
      for (size_t g = 0; g < 2; ++g) {
        const CompactGridStencil& st = stencils[g];
        const size_t g_off = g * n_grid;
        const auto bx = static_cast<size_t>(st.base.x);
        const auto by = static_cast<size_t>(st.base.y);
        const auto bz = static_cast<size_t>(st.base.z);
        for (int oz = 0; oz < 2; ++oz) {
          const double dz = (static_cast<double>(oz) - st.u.z) * dx;
          const size_t z_off = (bz + static_cast<size_t>(oz)) * nx;
          for (int oy = 0; oy < 2; ++oy) {
            const double dy = (static_cast<double>(oy) - st.u.y) * dx;
            const double wyz = st.wy[at(oy)] * st.wz[at(oz)];
            const size_t yz_off =
                g_off + ((z_off + by + static_cast<size_t>(oy)) * nx) + bx;
            for (int ox = 0; ox < 2; ++ox) {
              const double w = st.wx[at(ox)] * wyz;
              const glm::dvec3 d_ip((static_cast<double>(ox) - st.u.x) * dx, dy,
                                    dz);
              grid_[yz_off + static_cast<size_t>(ox)] +=
                  glm::dvec4(w * (mv_p + (A * d_ip)), w * m_p);
            }
          }
        }
      }
    }
  }

  // 2. Grid update: normalize, gravity, slip walls, pinned nodes
  const double mass_thresh = kGridMassEpsilon * m_p;
  const glm::dvec3 dv_gravity = dt * params_.gravity;
  const double wall_eps = 1e-4 * dx;
  const double wall_lo = derived_.wall_lo + wall_eps;
  const double wall_hi = derived_.wall_hi - wall_eps;
  const bool has_pin = params_.pin_x.has_value();
  const double pin_x = has_pin ? *params_.pin_x : 0.0;
  for (uint32_t g = 0; g < derived_.num_grids; ++g) {
    const double off = compact ? kCkOffsets[g] : 0.0;
    const size_t grid_base = static_cast<size_t>(g) * n_grid;
    for (size_t k = 0; k < nx; ++k) {
      const double x_z = (static_cast<double>(k) + off) * dx;
      const bool z_lo = x_z <= wall_lo;
      const bool z_hi = x_z >= wall_hi;
      for (size_t j = 0; j < nx; ++j) {
        const double x_y = (static_cast<double>(j) + off) * dx;
        const bool y_lo = x_y <= wall_lo;
        const bool y_hi = x_y >= wall_hi;
        const size_t row_base = grid_base + (((k * nx) + j) * nx);
        for (size_t i = 0; i < nx; ++i) {
          glm::dvec4& node = grid_[row_base + i];
          const double m = node.w;
          if (m > mass_thresh) {
            glm::dvec3 v = (glm::dvec3(node) / m) + dv_gravity;
            const double x_x = (static_cast<double>(i) + off) * dx;
            if (has_pin && x_x < pin_x) {
              v = glm::dvec3(0.0);
            } else {
              if ((x_x <= wall_lo && v.x < 0.0) ||
                  (x_x >= wall_hi && v.x > 0.0)) {
                v.x = 0.0;
              }
              if ((y_lo && v.y < 0.0) || (y_hi && v.y > 0.0)) {
                v.y = 0.0;
              }
              if ((z_lo && v.z < 0.0) || (z_hi && v.z > 0.0)) {
                v.z = 0.0;
              }
            }
            node = glm::dvec4(v, m);
          } else if (m != 0.0) {
            node.x = 0.0;
            node.y = 0.0;
            node.z = 0.0;
          }
        }
      }
    }
  }

  // 3. G2P, F update, advect, safety-net clamp
  for (size_t p = 0; p < n_particles; ++p) {
    const glm::dvec3 x_p = state.x[p];
    glm::dvec3 v_new(0.0);
    glm::dmat3 C_new(0.0);

    if (!compact) {
      const QuadraticStencil st = make_quadratic_stencil(x_p, derived_);
      const auto bx = static_cast<size_t>(st.base.x);
      const auto by = static_cast<size_t>(st.base.y);
      const auto bz = static_cast<size_t>(st.base.z);
      glm::dmat3 B(0.0);
      for (int oz = 0; oz < 3; ++oz) {
        const double dz = (static_cast<double>(oz) - st.u.z) * dx;
        const size_t z_off = (bz + static_cast<size_t>(oz)) * nx;
        for (int oy = 0; oy < 3; ++oy) {
          const double dy = (static_cast<double>(oy) - st.u.y) * dx;
          const double wyz = st.wy[at(oy)] * st.wz[at(oz)];
          const size_t yz_off =
              ((z_off + by + static_cast<size_t>(oy)) * nx) + bx;
          for (int ox = 0; ox < 3; ++ox) {
            const double w = st.wx[at(ox)] * wyz;
            const glm::dvec3 v_i(grid_[yz_off + static_cast<size_t>(ox)]);
            const glm::dvec3 d_ip((static_cast<double>(ox) - st.u.x) * dx, dy,
                                  dz);
            v_new += w * v_i;
            B += w * glm::outerProduct(v_i, d_ip);
          }
        }
      }
      C_new = (4.0 * inv_dx * inv_dx) * B;
    } else {
      const auto stencils = make_compact_stencils(x_p, derived_);
      glm::dvec3 v_sum(0.0);
      glm::dmat3 B(0.0);
      glm::dmat3 D(0.0);
      for (size_t g = 0; g < 2; ++g) {
        const CompactGridStencil& st = stencils[g];
        const size_t g_off = g * n_grid;
        const auto bx = static_cast<size_t>(st.base.x);
        const auto by = static_cast<size_t>(st.base.y);
        const auto bz = static_cast<size_t>(st.base.z);
        for (int oz = 0; oz < 2; ++oz) {
          const double dz = (static_cast<double>(oz) - st.u.z) * dx;
          const size_t z_off = (bz + static_cast<size_t>(oz)) * nx;
          for (int oy = 0; oy < 2; ++oy) {
            const double dy = (static_cast<double>(oy) - st.u.y) * dx;
            const double wyz = st.wy[at(oy)] * st.wz[at(oz)];
            const size_t yz_off =
                g_off + ((z_off + by + static_cast<size_t>(oy)) * nx) + bx;
            for (int ox = 0; ox < 2; ++ox) {
              const double w = st.wx[at(ox)] * wyz;
              const glm::dvec3 v_i(grid_[yz_off + static_cast<size_t>(ox)]);
              const glm::dvec3 d_ip((static_cast<double>(ox) - st.u.x) * dx, dy,
                                    dz);
              v_sum += w * v_i;
              B += w * glm::outerProduct(v_i, d_ip);
              D += w * glm::outerProduct(d_ip, d_ip);
            }
          }
        }
      }
      v_new = 0.5 * v_sum;
      C_new = B * glm::inverse(D);
    }

    state.F[p] = (glm::dmat3(1.0) + (dt * C_new)) * state.F[p];
    glm::dvec3 x_new = x_p + (dt * v_new);
    const double safe_lo = dx;
    const double safe_hi = params_.domain - dx;
    bool clamped = false;
    for (int a = 0; a < 3; ++a) {
      if (!(x_new[a] >= safe_lo)) {
        x_new[a] = safe_lo;
        v_new[a] = 0.0;
        clamped = true;
      } else if (!(x_new[a] <= safe_hi)) {
        x_new[a] = safe_hi;
        v_new[a] = 0.0;
        clamped = true;
      }
    }
    if (clamped) {
      ++last_clamp_count_;
    }
    state.x[p] = x_new;
    state.v[p] = v_new;
    state.C[p] = C_new;
  }

  state.step += 1;
  state.time += dt;
}

void CpuReference::run(ParticleState& state, uint32_t n) {
  for (uint32_t i = 0; i < n; ++i) {
    step(state);
  }
}

const SimParams& CpuReference::params() const { return params_; }

const Derived& CpuReference::derived() const { return derived_; }

std::span<const glm::dvec4> CpuReference::grid() const { return grid_; }

uint64_t CpuReference::last_clamp_count() const { return last_clamp_count_; }

uint64_t CpuReference::last_invalid_J_count() const {
  return last_invalid_J_count_;
}

}  // namespace ckmpm
