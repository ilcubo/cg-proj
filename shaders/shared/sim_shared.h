// Layout shared by C++ and GLSL: descriptor bindings, the uniform block and
// the push constants of the simulation passes.
//
// GLSL use (the include path is the shaders/ directory):
//   #extension GL_GOOGLE_include_directive : require
//   #include "shared/sim_shared.h"
//
// The field list of the uniform block is written once
// (CKMPM_SIM_UNIFORM_FIELDS) and expanded in both languages, so the two cannot
// drift apart.

#ifndef CKMPM_SIM_SHARED_H
#define CKMPM_SIM_SHARED_H

#ifdef __cplusplus

#include <glm/vec4.hpp>

#include <cstddef>
#include <cstdint>

#define CKMPM_CONST_U32 inline constexpr uint32_t
#define CKMPM_VEC4 glm::vec4
#define CKMPM_UVEC4 glm::uvec4

namespace ckmpm::gpu {

#else  // GLSL

#define CKMPM_CONST_U32 const uint
#define CKMPM_VEC4 vec4
#define CKMPM_UVEC4 uvec4

#endif

// Descriptor set 0, shared by every simulation pass. GLSL names: sim
// (uniforms), px, pv, pF, pC (particles), grid, push (push constants).
// kBindX/V: vec4 per particle (w unused). kBindF/C: three vec4 columns per
// particle at 3 * p + col (w unused). kBindGrid: xyz momentum (later
// velocity), w mass; num_grids * nodes_per_grid entries.
CKMPM_CONST_U32 kBindUniforms = 0;
CKMPM_CONST_U32 kBindX = 1;
CKMPM_CONST_U32 kBindV = 2;
CKMPM_CONST_U32 kBindF = 3;
CKMPM_CONST_U32 kBindC = 4;
CKMPM_CONST_U32 kBindGrid = 5;
CKMPM_CONST_U32 kBindAffine = 6;
CKMPM_CONST_U32 kBindBinHead = 7;
CKMPM_CONST_U32 kBindBinNext = 8;
CKMPM_CONST_U32 kBindCounters = 9;
CKMPM_CONST_U32 kBindBinCount = 10;
CKMPM_CONST_U32 kBindBinOffset = 11;
CKMPM_CONST_U32 kBindBinCursor = 12;
CKMPM_CONST_U32 kBindBinIndices = 13;
CKMPM_CONST_U32 kBindBinScanL1 = 14;
CKMPM_CONST_U32 kBindBinScanL2 = 15;

CKMPM_CONST_U32 kEmptyBin = 0xFFFFFFFFU;

// Must match local_size_x of every simulation shader.
CKMPM_CONST_U32 kWorkgroupSize = 64;
// Default G-coop workgroup width (SimParams::coop_width); each width has its
// own shader, shaders/p2g_gcoop_w<W>.comp.
CKMPM_CONST_U32 kCoopWorkgroupSize = 32;
CKMPM_CONST_U32 kScanLocalSize = 128;
CKMPM_CONST_U32 kScanBlockSize = 256;

// SimUniforms::counts.z and .w.
CKMPM_CONST_U32 kKernelQuadratic = 0;
CKMPM_CONST_U32 kKernelCompact = 1;
CKMPM_CONST_U32 kStrategyGLink = 0;
CKMPM_CONST_U32 kStrategyGCoop = 1;
CKMPM_CONST_U32 kStrategySAtom = 2;
CKMPM_CONST_U32 kStrategyGCser = 3;
// S-atom with fixed-point integer atomics (docs/methods/p2g-strategies.md,
// "S-atom-fx"): runs where float atomic add is missing.
CKMPM_CONST_U32 kStrategySAtomFx = 4;

// counters[] slots: 0 invalid det(F) (material), 1 G2P clamps (g2p),
// 2 S-atom-fx node updates whose int32 sums came within 2x of the int32
// range or wrapped (grid_update).
CKMPM_CONST_U32 kCounterInvalidJ = 0;
CKMPM_CONST_U32 kCounterClamps = 1;
CKMPM_CONST_U32 kCounterFxOverflow = 2;

// std140; vec4/uvec4 members only, so the C++ and GLSL layouts coincide.
//   gravity_dt  xyz gravity, w dt
//   h           x dx, y inv_dx, z particle mass, w particle volume
//   material    x mu, y lambda, z rho, w S-atom-fx scale S (0 otherwise)
//   grid_dims   xyz nodes per axis, w nodes per grid
//   counts      x particles, y grids, z kernel, w strategy
//   grid_offset xyz offset of grid g in units of dx
//   wall_lo/hi  xyz wall planes in metres
//   pin         x pin plane in metres, y 1.0 when enabled else 0.0
#define CKMPM_SIM_UNIFORM_FIELDS \
  CKMPM_VEC4 gravity_dt;         \
  CKMPM_VEC4 h;                  \
  CKMPM_VEC4 material;           \
  CKMPM_UVEC4 grid_dims;         \
  CKMPM_UVEC4 counts;            \
  CKMPM_VEC4 grid_offset[2];     \
  CKMPM_VEC4 wall_lo;            \
  CKMPM_VEC4 wall_hi;            \
  CKMPM_VEC4 pin;

#ifdef __cplusplus

struct SimUniforms {
  CKMPM_SIM_UNIFORM_FIELDS
};

// Push constants of every pass.
struct SimPush {
  uint32_t grid;
  uint32_t substep;
};

static_assert(sizeof(SimUniforms) == 160);
static_assert(offsetof(SimUniforms, grid_offset) == 80);
static_assert(offsetof(SimUniforms, wall_lo) == 112);
static_assert(offsetof(SimUniforms, wall_hi) == 128);
static_assert(offsetof(SimUniforms, pin) == 144);
static_assert(sizeof(SimPush) == 8);

}  // namespace ckmpm::gpu

#else  // GLSL

layout(std140, set = 0, binding = kBindUniforms) uniform SimUniforms{
    CKMPM_SIM_UNIFORM_FIELDS} sim;

layout(std430, set = 0, binding = kBindX) buffer ParticleX { vec4 px[]; };
layout(std430, set = 0, binding = kBindV) buffer ParticleV { vec4 pv[]; };
layout(std430, set = 0, binding = kBindF) buffer ParticleF { vec4 pF[]; };
layout(std430, set = 0, binding = kBindC) buffer ParticleC { vec4 pC[]; };
layout(std430, set = 0, binding = kBindGrid) buffer Grid { vec4 grid[]; };
layout(std430, set = 0, binding = kBindAffine) buffer ParticleA { vec4 pA[]; };
layout(std430, set = 0, binding = kBindBinHead) buffer BinHead {
  uint bin_head[];
};
layout(std430, set = 0, binding = kBindBinNext) buffer BinNext {
  uint bin_next[];
};
layout(std430, set = 0, binding = kBindCounters) buffer Counters {
  uint counters[];
};
layout(std430, set = 0, binding = kBindBinCount) buffer BinCount {
  uint bin_count[];
};
layout(std430, set = 0, binding = kBindBinOffset) buffer BinOffset {
  uint bin_offset[];
};
layout(std430, set = 0, binding = kBindBinCursor) buffer BinCursor {
  uint bin_cursor[];
};
layout(std430, set = 0, binding = kBindBinIndices) buffer BinIndices {
  uint bin_indices[];
};
layout(std430, set = 0, binding = kBindBinScanL1) buffer BinScanL1 {
  uint bin_scan_l1[];
};
layout(std430, set = 0, binding = kBindBinScanL2) buffer BinScanL2 {
  uint bin_scan_l2[];
};

mat3 load_F(uint p) {
  return mat3(pF[3u * p].xyz, pF[3u * p + 1u].xyz, pF[3u * p + 2u].xyz);
}

void store_F(uint p, mat3 m) {
  pF[3u * p] = vec4(m[0], 0.0);
  pF[3u * p + 1u] = vec4(m[1], 0.0);
  pF[3u * p + 2u] = vec4(m[2], 0.0);
}

mat3 load_C(uint p) {
  return mat3(pC[3u * p].xyz, pC[3u * p + 1u].xyz, pC[3u * p + 2u].xyz);
}

void store_C(uint p, mat3 m) {
  pC[3u * p] = vec4(m[0], 0.0);
  pC[3u * p + 1u] = vec4(m[1], 0.0);
  pC[3u * p + 2u] = vec4(m[2], 0.0);
}

mat3 load_A(uint p) {
  return mat3(pA[3u * p].xyz, pA[3u * p + 1u].xyz, pA[3u * p + 2u].xyz);
}

void store_A(uint p, mat3 m) {
  pA[3u * p] = vec4(m[0], 0.0);
  pA[3u * p + 1u] = vec4(m[1], 0.0);
  pA[3u * p + 2u] = vec4(m[2], 0.0);
}

// Grid indexing helpers. Every pass that touches the grid goes through these,
// so a particle outside the domain (or a NaN position) can never index out of
// bounds: the stencil's base node is clamped so all `stencil` nodes per axis
// are inside the grid (Q: stencil 3; CK: stencil 2).
ivec3 clamp_base_node(ivec3 base, int stencil) {
  return clamp(base, ivec3(0), ivec3(sim.grid_dims.xyz) - stencil);
}

// Linear index of node `node` (already in range) of grid `g`.
uint node_index(uint g, ivec3 node) {
  const uvec3 n = sim.grid_dims.xyz;
  return g * sim.grid_dims.w + (uint(node.z) * n.y + uint(node.y)) * n.x +
         uint(node.x);
}

// Decodes a linear per-grid node index into (ix, iy, iz).
ivec3 node_coords(uint node) {
  const uint nx = sim.grid_dims.x;
  const uint ny = sim.grid_dims.y;
  const uint ix = node % nx;
  const uint rem = node / nx;
  const uint iy = rem % ny;
  const uint iz = rem / ny;
  return ivec3(int(ix), int(iy), int(iz));
}

ivec3 q_base(vec3 x_p) {
  return clamp_base_node(ivec3(floor(x_p * sim.h.y - 0.5)), 3);
}

float q_weight_1d(float u, int off) {
  if (off == 0) {
    const float t = 1.5 - u;
    return 0.5 * t * t;
  }
  if (off == 1) {
    const float t = u - 1.0;
    return 0.75 - t * t;
  }
  const float t = u - 0.5;
  return 0.5 * t * t;
}

ivec3 ck_base(vec3 x_p, uint g) {
  return clamp_base_node(ivec3(floor(x_p * sim.h.y - sim.grid_offset[g].xyz)),
                         2);
}

const float kTwoPi = 6.28318530717958647692;
const float kInvTwoPi = 0.15915494309189533577;

vec3 k1_weight(vec3 u) {
  const vec3 r = clamp(abs(u), vec3(0.0), vec3(1.0));
  return (1.0 - r) + sin(kTwoPi * r) * kInvTwoPi;
}

// Computes dimensionless D_norm = D_p / dx^2 summed over both CK grids, and
// outputs the clamped base nodes on grids 0 and 1.
mat3 ck_inertia_norm(vec3 x_p, out ivec3 b0, out ivec3 b1) {
  const float inv_dx = sim.h.y;
  const vec3 xp_grid = x_p * inv_dx;
  b0 = ck_base(x_p, 0u);
  b1 = ck_base(x_p, 1u);
  mat3 D_norm = mat3(0.0);
  for (uint g = 0u; g < 2u; ++g) {
    const ivec3 base = (g == 0u) ? b0 : b1;
    const vec3 g_off = sim.grid_offset[g].xyz;
    const vec3 u = xp_grid - (vec3(base) + g_off);
    const vec3 w0 = k1_weight(u);
    const vec3 w[2] = vec3[2](w0, 1.0 - w0);
    for (int oz = 0; oz < 2; ++oz) {
      for (int oy = 0; oy < 2; ++oy) {
        for (int ox = 0; ox < 2; ++ox) {
          const float weight = w[ox].x * w[oy].y * w[oz].z;
          const vec3 r_ip = (vec3(base + ivec3(ox, oy, oz)) + g_off) - xp_grid;
          D_norm += weight * outerProduct(r_ip, r_ip);
        }
      }
    }
  }
  return D_norm;
}

layout(push_constant) uniform SimPush {
  uint grid;
  uint substep;
}
push;

#endif

#undef CKMPM_CONST_U32
#undef CKMPM_VEC4
#undef CKMPM_UVEC4

#endif  // CKMPM_SIM_SHARED_H
