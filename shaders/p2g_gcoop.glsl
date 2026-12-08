// G-coop P2G gather into grid `push.grid`: one workgroup per grid node,
// striding cooperatively across contiguous neighbor cell bins with
// shared-memory reduction (docs/methods/p2g-strategies.md).
//
// Body only: each p2g_gcoop_w<W>.comp defines CKMPM_COOP_WIDTH (threads per
// node, a power of two in [8, 128]) and includes this file. A compile-time
// width rather than a specialization constant, because `local_size_x_id`
// becomes OpExecutionModeId LocalSizeId in SPIR-V 1.6, which older
// validation layers (Ubuntu 22.04) reject.
#ifndef CKMPM_COOP_WIDTH
#error "define CKMPM_COOP_WIDTH before including p2g_gcoop.glsl"
#endif
#include "shared/sim_shared.h"
const uint kWidth = CKMPM_COOP_WIDTH;
layout(local_size_x = CKMPM_COOP_WIDTH) in;
// Neighbour bins per node: 27 for Q, 8 for CK.
const uint kMaxBins = 27u;

shared uint s_bin_count[kMaxBins];
shared uint s_bin_prefix[kMaxBins];
shared uint s_bin_start[kMaxBins];
shared ivec3 s_bin_coord[kMaxBins];
shared uint s_any;
shared uint s_total;
shared vec4 s_accum[kWidth];

void main() {
  // One workgroup per node. With fused grid dispatch the z groups cover
  // every grid: z = g * dims.z + k (docs/methods/sim-base.md).
  const ivec3 dims = ivec3(sim.grid_dims.xyz);
  const uint g = push.grid + gl_WorkGroupID.z / uint(dims.z);
  const ivec3 ijk = ivec3(gl_WorkGroupID.xy, gl_WorkGroupID.z % uint(dims.z));
  if (any(greaterThanEqual(ijk, dims))) {
    return;
  }

  const uint tid = gl_LocalInvocationID.x;

  ivec3 b_lo;
  ivec3 b_hi;
  if (sim.counts.z == kKernelQuadratic) {
    b_lo = max(ijk - 2, ivec3(0));
    b_hi = min(ijk, dims - 3);
  } else {
    b_lo = max(ijk - 1, ivec3(0));
    b_hi = min(ijk, dims - 2);
  }
  const ivec3 b_span = max(b_hi - b_lo + 1, ivec3(0));
  const uint nbins = uint(b_span.x * b_span.y * b_span.z);

  if (tid == 0u) {
    s_any = 0u;
  }
  barrier();

  // Strided, so widths below nbins (e.g. 8 or 16 threads for Q's 27 bins)
  // still load every bin.
  for (uint bi = tid; bi < nbins; bi += kWidth) {
    const uint sx = uint(b_span.x);
    const uint sy = uint(b_span.y);
    const int bx = b_lo.x + int(bi % sx);
    const uint rem = bi / sx;
    const int by = b_lo.y + int(rem % sy);
    const int bz = b_lo.z + int(rem / sy);
    const ivec3 b = ivec3(bx, by, bz);
    const uint bidx = node_index(g, b);
    const uint cnt = bin_count[bidx];
    s_bin_count[bi] = cnt;
    s_bin_coord[bi] = b;
    s_bin_start[bi] = (cnt > 0u) ? bin_offset[bidx] : 0u;
    if (cnt > 0u) {
      atomicOr(s_any, 1u);
    }
  }

  barrier();
  if (s_any == 0u) {
    return;
  }
  if (tid == 0u) {
    uint acc = 0u;
    for (uint i = 0u; i < nbins; ++i) {
      s_bin_prefix[i] = acc;
      acc += s_bin_count[i];
    }
    s_total = acc;
  }

  barrier();
  const uint total = s_total;

  const float dx = sim.h.x;
  const float inv_dx = sim.h.y;
  const float m_p = sim.h.z;
  const vec3 g_off = sim.grid_offset[g].xyz;
  const vec3 x_i = (vec3(ijk) + g_off) * dx;
  const uint indices_base = g * sim.counts.x;
  const bool is_quad = (sim.counts.z == kKernelQuadratic);

  float mass = 0.0;
  vec3 mom = vec3(0.0);

  if (tid < total) {
    uint lo = 0u;
    uint hi = nbins;
    while (lo + 1u < hi) {
      const uint mid = (lo + hi) >> 1u;
      if (s_bin_prefix[mid] <= tid) {
        lo = mid;
      } else {
        hi = mid;
      }
    }
    uint bi = lo;

    for (uint k = tid; k < total; k += kWidth) {
      while (bi + 1u < nbins && k >= s_bin_prefix[bi + 1u]) {
        ++bi;
      }
      const uint p =
          bin_indices[indices_base + s_bin_start[bi] + (k - s_bin_prefix[bi])];
      const ivec3 b = s_bin_coord[bi];
      const vec3 x_p = px[p].xyz;
      float w;
      if (is_quad) {
        const ivec3 off = ijk - b;
        const vec3 u = x_p * inv_dx - vec3(b);
        w = q_weight_1d(u.x, off.x) * q_weight_1d(u.y, off.y) *
            q_weight_1d(u.z, off.z);
      } else {
        const bvec3 off1 = notEqual(ijk, b);
        const vec3 u = x_p * inv_dx - (vec3(b) + g_off);
        const vec3 w0 = k1_weight(u);
        const vec3 wa = mix(w0, 1.0 - w0, off1);
        w = wa.x * wa.y * wa.z;
      }
      const vec3 d_ip = x_i - x_p;
      mass += w * m_p;
      mom += w * (m_p * pv[p].xyz + load_A(p) * d_ip);
    }
  }

  s_accum[tid] = vec4(mom, mass);
  for (uint stride = kWidth >> 1u; stride >= 1u; stride >>= 1u) {
    barrier();
    if (tid < stride) {
      s_accum[tid] += s_accum[tid + stride];
    }
  }

  if (tid == 0u) {
    grid[node_index(g, ijk)] = s_accum[0];
  }
}
