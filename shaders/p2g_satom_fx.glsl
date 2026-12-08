// S-atom-fx P2G scatter body, included by p2g_satom_fx.comp (subgroup merge)
// and p2g_satom_fx_direct.comp (one atomic per lane and node; ablation),
// which define FX_SUBGROUP as 1 or 0.
//
// S-atom (one thread per particle) with fixed-point int32 atomics, for GPUs
// without shaderBufferFloat32AtomicAdd. Each contribution is rounded to a
// multiple of 1/S (S = sim.material.w) and added with integer atomicAdd;
// integer addition is associative, so node sums do not depend on thread order
// (bitwise reproducible). Units: mass in particle masses (the weight w),
// momentum in particle mass * m/s; grid_update converts back to floats. The
// grid buffer is reinterpreted as ivec4 (an all-zero vec4 from clear_grid is
// an all-zero ivec4).
//
// Subgroup merge: lanes whose stencil starts at the same base node touch the
// same nodes, so they add their (already rounded) contributions with
// subgroupAdd and one lane issues the atomics. The subgroup first counts the
// runs of equal base nodes along its lanes (particles are stored in spatial
// order, so neighbouring lanes usually share a stencil); with at most
// kFxMaxRounds runs it merges one base node per round (smallest first),
// otherwise (e.g. uniform, one particle per cell) every lane uses direct
// atomics. Integer subgroupAdd is exact, so merging keeps the sums bitwise
// identical.
#include "shared/sim_shared.h"
layout(local_size_x = kWorkgroupSize) in;

layout(std430, set = 0, binding = kBindGrid) buffer GridFx { ivec4 grid_fx[]; };

const uint kFxMaxRounds = 8u;

// One contribution may not exceed 2^30 steps: the float -> int conversion of
// an out-of-range value is undefined, and the clamp keeps a single wild
// particle from wrapping a node by itself.
const float kFxContributionLimit = 1073741824.0;

int to_fixed(float v) {
  return int(floor(clamp(v * sim.material.w, -kFxContributionLimit,
                         kFxContributionLimit) + 0.5));
}

void add_node(uint idx, ivec4 c) {
  if (c == ivec4(0)) {
    return;
  }
  atomicAdd(grid_fx[idx].x, c.x);
  atomicAdd(grid_fx[idx].y, c.y);
  atomicAdd(grid_fx[idx].z, c.z);
  atomicAdd(grid_fx[idx].w, c.w);
}

// A particle's stencil on grid g: n nodes per axis from `base`, per-axis
// weights W[o] = (wx, wy, wz) of offset o, node positions offset by g_off
// cells. fix_o / fix_dw: the mass correction of exact_mass().
struct Stencil {
  uint g;
  ivec3 base;
  int n;
  vec3 W[3];
  vec3 g_off;
  ivec3 fix_o;
  int fix_dw;
};

precise float node_weight(Stencil s, ivec3 o) {
  precise const float w = s.W[o.x].x * s.W[o.y].y * s.W[o.z].z;
  return w;
}

// The weights of one particle on one grid sum to 1 (partition of unity), but
// rounding each one separately loses mass on average: many are tiny products
// that round to 0. Give the leftover S - sum(rounded) to the heaviest node,
// so every particle deposits exactly S, i.e. exactly its mass, and the grid
// conserves mass to the last integer.
void exact_mass(inout Stencil s) {
  int sum = 0;
  float best = -1.0;
  s.fix_o = ivec3(0);
  for (int oz = 0; oz < s.n; ++oz) {
    for (int oy = 0; oy < s.n; ++oy) {
      for (int ox = 0; ox < s.n; ++ox) {
        const ivec3 o = ivec3(ox, oy, oz);
        const float w = node_weight(s, o);
        sum += to_fixed(w);
        if (w > best) {
          best = w;
          s.fix_o = o;
        }
      }
    }
  }
  s.fix_dw = int(sim.material.w) - sum;
}

// Rounded contribution of the particle to node base + o. `precise` stops
// the compiler from contracting these into fused multiply-adds differently in
// the two shader variants: a one-ulp difference can round to another
// integer, and merged and direct runs are meant to be bitwise identical.
ivec4 contribution(Stencil s, ivec3 o, vec3 x_p, vec3 v_p, mat3 A_units) {
  const float w = node_weight(s, o);
  precise const vec3 d_ip = (vec3(s.base + o) + s.g_off) * sim.h.x - x_p;
  precise const vec3 mom = w * (v_p + A_units * d_ip);
  const int dw = o == s.fix_o ? s.fix_dw : 0;
  return ivec4(to_fixed(mom.x), to_fixed(mom.y), to_fixed(mom.z),
               to_fixed(w) + dw);
}

const uint kNoRound = 0xFFFFFFFFu;

void scatter(bool live, Stencil s, vec3 x_p, vec3 v_p, mat3 A_units) {
  // This lane's merge round (kNoRound: direct atomics), whether it issues
  // that round's atomics, and the subgroup's number of rounds (uniform).
  uint my_round = kNoRound;
  bool leader = false;
  uint rounds = 0u;
#if FX_SUBGROUP
  const uint key = live ? node_index(s.g, s.base) : 0xFFFFFFFFu;
  const uint prev = subgroupShuffleUp(key, 1u);
  const uint runs = subgroupBallotBitCount(subgroupBallot(
      live && (gl_SubgroupInvocationID == 0u || key != prev)));
  if (runs <= kFxMaxRounds) {
    // At most `runs` distinct base nodes: one round each, smallest first.
    bool done = !live;
    for (uint r = 0u; r < kFxMaxRounds; ++r) {
      const uint leader_key = subgroupMin(done ? 0xFFFFFFFFu : key);
      if (leader_key == 0xFFFFFFFFu) {
        break;
      }
      const bool mine = !done && key == leader_key;
      const uvec4 members = subgroupBallot(mine);
      if (mine) {
        my_round = r;
        leader = gl_SubgroupInvocationID == subgroupBallotFindLSB(members);
      }
      done = done || mine;
      rounds = r + 1u;
    }
  }
#endif
  for (int oz = 0; oz < s.n; ++oz) {
    for (int oy = 0; oy < s.n; ++oy) {
      for (int ox = 0; ox < s.n; ++ox) {
        const ivec3 o = ivec3(ox, oy, oz);
        const ivec4 c =
            live ? contribution(s, o, x_p, v_p, A_units) : ivec4(0);
        const uint idx = node_index(s.g, s.base + o);
#if FX_SUBGROUP
        for (uint r = 0u; r < rounds; ++r) {
          const ivec4 sum = subgroupAdd(my_round == r ? c : ivec4(0));
          if (leader && my_round == r) {
            add_node(idx, sum);
          }
        }
#endif
        if (live && my_round == kNoRound) {
          add_node(idx, c);
        }
      }
    }
  }
}

void main() {
  const uint p = gl_GlobalInvocationID.x;
  // No early return: out-of-range lanes stay in the subgroup operations.
  const bool live = p < sim.counts.x;
  const uint pp = live ? p : 0u;
  const vec3 x_p = px[pp].xyz;
  const vec3 v_p = pv[pp].xyz;
  // S-atom deposits w * (m_p v_p + A_p d); here divided by m_p.
  const mat3 A_units = load_A(pp) * (1.0 / sim.h.z);
  const float inv_dx = sim.h.y;

  if (sim.counts.z == kKernelQuadratic) {
    Stencil s;
    s.g = 0u;
    s.base = q_base(x_p);
    s.n = 3;
    s.g_off = vec3(0.0);
    const vec3 u = x_p * inv_dx - vec3(s.base);
    for (int o = 0; o < 3; ++o) {
      s.W[o] = vec3(q_weight_1d(u.x, o), q_weight_1d(u.y, o),
                    q_weight_1d(u.z, o));
    }
    exact_mass(s);
    scatter(live, s, x_p, v_p, A_units);
  } else {
    for (uint g = 0u; g < 2u; ++g) {
      Stencil s;
      s.g = g;
      s.base = ck_base(x_p, g);
      s.n = 2;
      s.g_off = sim.grid_offset[g].xyz;
      const vec3 w0 = k1_weight(x_p * inv_dx - (vec3(s.base) + s.g_off));
      s.W[0] = w0;
      s.W[1] = 1.0 - w0;
      s.W[2] = vec3(0.0);
      exact_mass(s);
      scatter(live, s, x_p, v_p, A_units);
    }
  }
}
