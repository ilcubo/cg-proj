#include "sim/strategy_select.hpp"

#include "gpu/commands.hpp"
#include "gpu/context.hpp"
#include "gpu/timer.hpp"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <limits>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace ckmpm {

std::vector<StrategyChoice> selection_candidates(bool float32_atomic_add,
                                                 bool subgroup_merge) {
  std::vector<StrategyChoice> c = {
      {.strategy = Strategy::GLink},
      {.strategy = Strategy::GCoop, .coop_width = 16},
      {.strategy = Strategy::GCoop, .coop_width = 32},
  };
  if (float32_atomic_add) {
    c.push_back({.strategy = Strategy::SAtom});
  }
  c.push_back({.strategy = Strategy::SAtomFx, .fx_subgroup = false});
  if (subgroup_merge) {
    c.push_back({.strategy = Strategy::SAtomFx, .fx_subgroup = true});
  }
  return c;
}

namespace {

// Runs `steps` substeps of `sim` in one submission; returns their GPU ms.
double timed_batch(OneShot& one_shot, GpuTimer& timer, GpuSimulator& sim,
                   uint32_t steps) {
  one_shot.run([&](VkCommandBuffer cmd) {
    timer.reset(cmd);
    const uint32_t scope = timer.begin(cmd, "probe");
    sim.record(cmd, nullptr, steps);
    timer.end(cmd, scope);
  });
  sim.advance_counters(steps);
  const std::vector<TimedScope> scopes = timer.resolve();
  return scopes.empty() ? 0.0 : scopes.front().ms;
}

}  // namespace

StrategySelection select_strategy(GpuContext& context, const SimParams& params,
                                  const ParticleState& initial) {
  const auto t0 = std::chrono::steady_clock::now();
  struct Candidate {
    StrategyChoice choice;
    std::unique_ptr<GpuSimulator> sim;
    double best = std::numeric_limits<double>::infinity();
    uint32_t rounds = 0;
    bool active = true;
  };
  std::vector<Candidate> candidates;
  for (const StrategyChoice& choice : selection_candidates(
           context.float32_atomic_add(), context.subgroup_merge())) {
    SimParams p = params;
    p.strategy = choice.strategy;
    p.coop_width = choice.coop_width;
    p.fx_subgroup = choice.fx_subgroup;
    candidates.push_back(
        {.choice = choice, .sim = GpuSimulator::create(context, p, initial)});
  }

  StrategySelection out;
  OneShot one_shot(context);
  GpuTimer timer(context, 1);
  for (uint32_t steps = 0;
       out.gpu_ms < kSelectWarmupGpuMs && steps < kSelectMaxWarmupSteps;
       steps += kSelectProbeSteps) {
    out.gpu_ms += timed_batch(one_shot, timer, *candidates.front().sim,
                              kSelectProbeSteps);
  }
  for (uint32_t round = 0; round < kSelectRounds; ++round) {
    for (Candidate& c : candidates) {
      if (!c.active) {
        continue;
      }
      const double ms = timed_batch(one_shot, timer, *c.sim, kSelectProbeSteps);
      out.gpu_ms += ms;
      c.best = std::min(c.best, ms / kSelectProbeSteps);
      ++c.rounds;
    }
    if (round == 0) {
      double best = std::numeric_limits<double>::infinity();
      for (const Candidate& c : candidates) {
        best = std::min(best, c.best);
      }
      for (Candidate& c : candidates) {
        c.active = c.best <= kSelectDropFactor * best;
      }
    }
  }

  size_t winner = 0;
  for (size_t i = 0; i < candidates.size(); ++i) {
    out.probes.push_back({.choice = candidates[i].choice,
                          .ms_per_substep = candidates[i].best,
                          .rounds = candidates[i].rounds});
    if (candidates[i].best < candidates[winner].best) {
      winner = i;
    }
  }
  out.choice = candidates[winner].choice;
  out.sim = std::move(candidates[winner].sim);
  candidates.clear();  // free the other simulators before the run
  out.sim->upload(initial);
  out.wall_ms = std::chrono::duration<double, std::milli>(
                    std::chrono::steady_clock::now() - t0)
                    .count();
  return out;
}

}  // namespace ckmpm
