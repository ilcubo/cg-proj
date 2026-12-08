#pragma once

#include "sim/gpu_simulator.hpp"
#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace ckmpm {

class GpuContext;

// One P2G strategy setting (coop_width only matters for G-coop, fx_subgroup
// only for S-atom-fx).
struct StrategyChoice {
  Strategy strategy = Strategy::GLink;
  uint32_t coop_width = gpu::kCoopWorkgroupSize;
  bool fx_subgroup = true;
};

struct StrategyProbe {
  StrategyChoice choice;
  double ms_per_substep = 0.0;  // best round, GPU time per substep
  uint32_t rounds = 0;          // rounds timed (fewer if dropped)
};

// Result of select_strategy: the fastest candidate's simulator, reset to the
// initial state, plus what the selection cost.
struct StrategySelection {
  std::unique_ptr<GpuSimulator> sim;
  StrategyChoice choice;
  std::vector<StrategyProbe> probes;  // in candidate order
  double gpu_ms = 0.0;   // GPU time of every warm-up and probe substep
  double wall_ms = 0.0;  // wall time of the whole selection, incl. creating
                         // each candidate's simulator (pipelines, buffers)
};

// Candidates: G-link, G-coop at widths 16 and 32 (the best widths on Iris Xe
// for CK and Q, docs/results/2026-12-05-p2g-ablations-iris-xe/), S-atom when
// the device has float32 atomic add, S-atom-fx with direct atomics, and
// S-atom-fx with subgroup merge when the device supports it (which of the two
// is faster depends on the scene: merging wins clustered scenes and loses
// uniform ones on Iris Xe). G-cser is left out (slower than G-link in every
// ablation case).
std::vector<StrategyChoice> selection_candidates(bool float32_atomic_add,
                                                 bool subgroup_merge);

// Selection schedule (see select_strategy).
inline constexpr double kSelectWarmupGpuMs = 100.0;
inline constexpr uint32_t kSelectMaxWarmupSteps = 256;
inline constexpr uint32_t kSelectProbeSteps = 8;
inline constexpr uint32_t kSelectRounds = 3;
inline constexpr double kSelectDropFactor = 1.5;

// Init-time selector (spec §9 stretch). Creates one simulator per candidate
// from `initial` (all alive at once, so it needs that much GPU memory), then:
//  1. warm-up: runs the first candidate untimed in batches of
//     kSelectProbeSteps until kSelectWarmupGpuMs of GPU time (at most
//     kSelectMaxWarmupSteps), so the GPU clock has ramped up (on Iris Xe the
//     first ~10 substeps run 2-3x slower than later ones);
//  2. kSelectRounds rounds; each round times kSelectProbeSteps substeps of
//     every remaining candidate in turn, so they see the same clock state.
//     After the first round, candidates slower than kSelectDropFactor x the
//     best are dropped;
//  3. keeps the candidate with the lowest per-round minimum (ties: earlier
//     candidate), reset to `initial`.
// `params.strategy` / `coop_width` are ignored.
StrategySelection select_strategy(GpuContext& context, const SimParams& params,
                                  const ParticleState& initial);

}  // namespace ckmpm
