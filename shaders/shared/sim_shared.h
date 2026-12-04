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

// Must match local_size_x of every simulation shader.
CKMPM_CONST_U32 kWorkgroupSize = 64;

// SimUniforms::counts.z and .w.
CKMPM_CONST_U32 kKernelQuadratic = 0;
CKMPM_CONST_U32 kKernelCompact = 1;
CKMPM_CONST_U32 kStrategyGLink = 0;
CKMPM_CONST_U32 kStrategyGCoop = 1;
CKMPM_CONST_U32 kStrategySAtom = 2;

// std140; vec4/uvec4 members only, so the C++ and GLSL layouts coincide.
//   gravity_dt  xyz gravity, w dt
//   h           x dx, y inv_dx, z particle mass, w particle volume
//   material    x mu, y lambda, z rho
//   grid_dims   xyz nodes per axis, w nodes per grid
//   counts      x particles, y grids, z kernel, w strategy
//   grid_offset xyz offset of grid g in units of dx
//   wall_lo/hi  xyz wall planes in metres
#define CKMPM_SIM_UNIFORM_FIELDS \
  CKMPM_VEC4 gravity_dt;         \
  CKMPM_VEC4 h;                  \
  CKMPM_VEC4 material;           \
  CKMPM_UVEC4 grid_dims;         \
  CKMPM_UVEC4 counts;            \
  CKMPM_VEC4 grid_offset[2];     \
  CKMPM_VEC4 wall_lo;            \
  CKMPM_VEC4 wall_hi;

#ifdef __cplusplus

struct SimUniforms {
  CKMPM_SIM_UNIFORM_FIELDS
};

// Push constants of every pass.
struct SimPush {
  uint32_t grid;
  uint32_t substep;
};

static_assert(sizeof(SimUniforms) == 144);
static_assert(offsetof(SimUniforms, grid_offset) == 80);
static_assert(offsetof(SimUniforms, wall_lo) == 112);
static_assert(offsetof(SimUniforms, wall_hi) == 128);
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
