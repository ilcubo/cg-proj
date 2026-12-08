#include "gpu/selftest_strategies.hpp"

#include "gpu/commands.hpp"
#include "gpu/context.hpp"
#include "sim/gpu_simulator.hpp"
#include "sim/metrics.hpp"
#include "sim/particles.hpp"
#include "sim/scene.hpp"
#include "sim/sim_params.hpp"

#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace ckmpm {

namespace {

constexpr uint32_t kSelftestBatch = 64;

std::string_view kernel_label(Kernel k) {
  return k == Kernel::Compact ? "ck" : "q";
}

std::string_view strategy_label(Strategy s) {
  switch (s) {
    case Strategy::GCoop:
      return "gcoop";
    case Strategy::SAtom:
      return "satom";
    case Strategy::GCser:
      return "gcser";
    case Strategy::SAtomFx:
      return "satomfx";
    case Strategy::GLink:
      break;
  }
  return "glink";
}

void run_steps(GpuContext& ctx, GpuSimulator& sim, uint32_t total_steps) {
  OneShot one_shot(ctx);
  uint32_t remaining = total_steps;
  while (remaining > 0) {
    const uint32_t batch = std::min(remaining, kSelftestBatch);
    one_shot.run([&](VkCommandBuffer cmd) { sim.record(cmd, nullptr, batch); });
    sim.advance_counters(batch);
    remaining -= batch;
  }
}

struct RunOutput {
  ParticleState state;
  double max_mass_rel_err = 0.0;
  uint32_t fx_overflow = 0;
};

RunOutput run_strategy(GpuContext& ctx, const SimParams& params,
                       const ParticleState& initial, uint32_t steps) {
  const Derived derived = derive(params);
  const auto sim = GpuSimulator::create(ctx, params, initial);
  run_steps(ctx, *sim, steps);

  const std::vector<glm::vec4> grid = sim->download_grid();
  const double total_mass =
      static_cast<double>(initial.size()) * derived.particle_mass;
  double max_rel_err = 0.0;
  for (uint32_t g = 0; g < derived.num_grids; ++g) {
    double grid_mass = 0.0;
    const size_t base = static_cast<size_t>(g) * derived.nodes_per_grid;
    for (uint32_t i = 0; i < derived.nodes_per_grid; ++i) {
      grid_mass += static_cast<double>(grid[base + i].w);
    }
    const double rel = std::abs(grid_mass - total_mass) / total_mass;
    max_rel_err = std::max(max_rel_err, rel);
  }
  return {.state = sim->download(),
          .max_mass_rel_err = max_rel_err,
          .fx_overflow = sim->download_counters().fx_overflow};
}

bool check_match(std::string_view label, const SimParams& params,
                 const ParticleState& test, const ParticleState& ref,
                 double max_mass_rel_err, const Errors& tol) {
  const Derived derived = derive(params);
  const Errors errors =
      compare(test, ref, params.domain, velocity_scale(params, derived));
  const Validity validity = check_validity(test);
  const bool ok = within(errors, tol) && validity.finite &&
                  validity.min_det_F > 0.0 && std::isfinite(max_mass_rel_err) &&
                  max_mass_rel_err < 1e-5;
  std::string width;
  if (params.strategy == Strategy::GCoop) {
    width = std::format("-{}", params.coop_width);
  } else if (params.strategy == Strategy::SAtomFx && !params.fx_subgroup) {
    width = "-direct";
  }
  std::println(
      "{}[{},{}{}]: pos={:.3e} vel={:.3e} F={:.3e} mass_err={:.3e} ({})", label,
      kernel_label(params.kernel), strategy_label(params.strategy), width,
      errors.pos_rmse_norm, errors.vel_rel_l2, errors.F_rel_fro,
      max_mass_rel_err, ok ? "PASS" : "FAIL");
  return ok;
}

bool check_satom_rejected(GpuContext& ctx) {
  SimParams params{};
  params.strategy = Strategy::SAtom;
  const ParticleState initial = make_scene(params, "block");
  bool threw = false;
  try {
    (void)GpuSimulator::create(ctx, params, initial);
  } catch (const std::runtime_error& e) {
    const std::string_view msg = e.what();
    threw = msg.contains("SAtom");
    std::println("strategy_satom_reject: {} (PASS)", msg);
  }
  if (!threw) {
    std::println("strategy_satom_reject: did not throw expected error (FAIL)");
  }
  return threw;
}

bool check_3level_scan(GpuContext& ctx, Kernel kernel) {
  // cells = 41 -> 42^3 = 74,088 > 256^2 = 65,536 nodes/grid (3 scan levels).
  SimParams params{};
  params.kernel = kernel;
  params.cells = 41;
  const Derived derived = derive(params);

  ParticleState initial = ParticleState::with_count(8);
  for (size_t i = 0; i < 8; ++i) {
    const double ox = (i & 1U) != 0U ? 0.45 : 0.40;
    const double oy = (i & 2U) != 0U ? 0.55 : 0.50;
    const double oz = (i & 4U) != 0U ? 0.65 : 0.60;
    initial.x[i] = {ox * params.domain, oy * params.domain, oz * params.domain};
  }

  SimParams ref_params = params;
  ref_params.strategy = Strategy::GLink;
  const RunOutput ref = run_strategy(ctx, ref_params, initial, 1);

  SimParams test_params = params;
  test_params.strategy = Strategy::GCoop;
  const RunOutput test = run_strategy(ctx, test_params, initial, 1);

  constexpr Errors kTol1Step{
      .pos_rmse_norm = 1e-6, .vel_rel_l2 = 1e-5, .F_rel_fro = 1e-5};
  return check_match("strategy_scan3", test_params, test.state, ref.state,
                     test.max_mass_rel_err, kTol1Step) &&
         derived.nodes_per_grid > 65'536U;
}

// Fused grid dispatch does the same arithmetic per node as one dispatch per
// grid (CK: two grids). Runs are not bitwise reproducible even without it:
// the bins are filled with atomics, so the summation order changes between
// runs. So the fused run is checked with the strategy tolerances, and the
// run-to-run noise of the per-grid recording is printed next to it.
bool check_fused_grids(GpuContext& ctx, Strategy strategy) {
  SimParams params{};
  params.kernel = Kernel::Compact;
  params.strategy = strategy;
  params.coop_width = default_coop_width(Kernel::Compact);
  SimParams fused_params = params;
  fused_params.fuse_grids = true;
  const ParticleState initial = make_scene(params, "block");
  const Derived derived = derive(params);
  const double v_scale = velocity_scale(params, derived);

  constexpr Errors kTol1Step{
      .pos_rmse_norm = 1e-6, .vel_rel_l2 = 1e-5, .F_rel_fro = 1e-5};
  constexpr Errors kTol200Steps{
      .pos_rmse_norm = 1e-5, .vel_rel_l2 = 1e-4, .F_rel_fro = 1e-4};
  bool ok = true;
  for (const auto& [steps, tol] :
       {std::pair{1U, kTol1Step}, std::pair{200U, kTol200Steps}}) {
    const RunOutput per_grid = run_strategy(ctx, params, initial, steps);
    const RunOutput again = run_strategy(ctx, params, initial, steps);
    const RunOutput fused = run_strategy(ctx, fused_params, initial, steps);
    const Errors noise =
        compare(again.state, per_grid.state, params.domain, v_scale);
    std::println(
        "fused_grids_noise[ck,{}]: {} steps per-grid vs per-grid "
        "pos={:.3e} vel={:.3e} F={:.3e}",
        strategy_label(strategy), steps, noise.pos_rmse_norm, noise.vel_rel_l2,
        noise.F_rel_fro);
    ok &= check_match(std::format("fused_grids_{}step", steps), fused_params,
                      fused.state, per_grid.state, fused.max_mass_rel_err, tol);
  }
  return ok;
}

bool same_bits(const ParticleState& a, const ParticleState& b) {
  return a.x == b.x && a.v == b.v && a.F == b.F && a.C == b.C;
}

// S-atom-fx sums are integers, so the result must not depend on thread order
// or on the subgroup merge: two merged runs and a direct run of a scene with
// shared stencils must agree bit for bit (G-link does not, run to run).
bool check_fx_bitwise(GpuContext& ctx, Kernel kernel) {
  SimParams params{};
  params.kernel = kernel;
  params.strategy = Strategy::SAtomFx;
  const ParticleState initial = make_scene(params, "clustered");
  constexpr uint32_t kSteps = 100;
  const RunOutput a = run_strategy(ctx, params, initial, kSteps);
  const RunOutput b = run_strategy(ctx, params, initial, kSteps);
  SimParams direct = params;
  direct.fx_subgroup = false;
  const RunOutput c = run_strategy(ctx, direct, initial, kSteps);
  const bool repeat = same_bits(a.state, b.state);
  const bool merge = same_bits(a.state, c.state);
  const bool ok = repeat && merge && a.fx_overflow == 0 && c.fx_overflow == 0;
  std::println(
      "satomfx_bitwise[{}]: clustered {} steps, run twice {}, merged vs "
      "direct {}, overflow {} ({})",
      kernel_label(kernel), kSteps, repeat ? "identical" : "DIFFER",
      merge ? "identical" : "DIFFER", a.fx_overflow + c.fx_overflow,
      ok ? "PASS" : "FAIL");
  return ok;
}

// Fused grid dispatch changes how clear_grid and grid_update are grouped into
// dispatches, not what any node computes, and S-atom-fx's p2g is one
// dispatch either way: with integer sums, CK fused and per-grid must agree
// bit for bit (the gather strategies can only be compared with tolerances,
// check_fused_grids).
bool check_fx_fused_bitwise(GpuContext& ctx) {
  SimParams params{};
  params.kernel = Kernel::Compact;
  params.strategy = Strategy::SAtomFx;
  const ParticleState initial = make_scene(params, "clustered");
  constexpr uint32_t kSteps = 100;
  const RunOutput per_grid = run_strategy(ctx, params, initial, kSteps);
  SimParams fused = params;
  fused.fuse_grids = true;
  const RunOutput out = run_strategy(ctx, fused, initial, kSteps);
  const bool same = same_bits(per_grid.state, out.state);
  const bool ok = same && out.fx_overflow == 0;
  std::println(
      "satomfx_fused_bitwise[ck]: clustered {} steps, fused vs per-grid {} "
      "({})",
      kSteps, same ? "identical" : "DIFFER", ok ? "PASS" : "FAIL");
  return ok;
}

// A scale too fine for the node sums (2^28: range +-8 particle masses) must
// trip the wrap detector in grid_update.
bool check_fx_overflow_detected(GpuContext& ctx) {
  SimParams params{};
  params.kernel = Kernel::Quadratic;
  params.strategy = Strategy::SAtomFx;
  params.fx_scale_log2 = 28;
  const ParticleState initial = make_scene(params, "clustered");
  const RunOutput out = run_strategy(ctx, params, initial, 1);
  const bool ok = out.fx_overflow > 0;
  std::println("satomfx_overflow_detect: scale 2^28, {} node updates ({})",
               out.fx_overflow, ok ? "PASS" : "FAIL");
  return ok;
}

}  // namespace

bool run_strategy_checks(GpuContext& ctx) {
  const bool has_satom = ctx.float32_atomic_add();
  std::println("float32_atomic_add: {} ({})",
               has_satom ? "supported" : "unsupported", ctx.device_name());

  bool all_ok = true;
  if (!has_satom) {
    all_ok &= check_satom_rejected(ctx);
  }

  // G-coop at the default width plus the sweep's extremes: 8 threads load
  // Q's 27 bins in a strided loop, 128 is the largest supported width.
  struct Variant {
    Strategy strategy;
    uint32_t coop_width = gpu::kCoopWorkgroupSize;
    bool fx_subgroup = true;
  };
  std::vector<Variant> variants{
      {.strategy = Strategy::GCoop},
      {.strategy = Strategy::GCoop, .coop_width = 8},
      {.strategy = Strategy::GCoop, .coop_width = 128},
      {.strategy = Strategy::GCser},
      {.strategy = Strategy::SAtomFx, .fx_subgroup = false}};
  if (ctx.subgroup_merge()) {
    variants.push_back({.strategy = Strategy::SAtomFx});
  }
  if (has_satom) {
    variants.push_back({.strategy = Strategy::SAtom});
  }

  // FP32 reordering tolerances vs G-link: cooperative shared-memory reduction
  // and atomic scatter accumulate node sums in a different order than G-link's
  // linked-list traversal, so rounding diverges slightly from O(1e-7) at step 1
  // to O(1e-5) after 200 elastic wave steps.
  constexpr Errors kTol1Step{
      .pos_rmse_norm = 1e-6, .vel_rel_l2 = 1e-5, .F_rel_fro = 1e-5};
  constexpr Errors kTol200Steps{
      .pos_rmse_norm = 1e-5, .vel_rel_l2 = 1e-4, .F_rel_fro = 1e-4};
  // S-atom-fx rounds every contribution to a step of 2^-18 (in particle
  // masses and particle mass * m/s), coarser than FP32 reordering: 10x the
  // position and velocity tolerance. The CPU-reference check (--check-every)
  // stays the accuracy test.
  constexpr Errors kTol200StepsFx{
      .pos_rmse_norm = 1e-4, .vel_rel_l2 = 1e-3, .F_rel_fro = 1e-4};

  for (const Kernel kernel : {Kernel::Quadratic, Kernel::Compact}) {
    SimParams ref_params{};
    ref_params.kernel = kernel;
    ref_params.strategy = Strategy::GLink;
    const ParticleState initial = make_scene(ref_params, "block");
    const RunOutput ref_1 = run_strategy(ctx, ref_params, initial, 1);
    const RunOutput ref_200 = run_strategy(ctx, ref_params, initial, 200);

    for (const Variant& variant : variants) {
      SimParams test_params = ref_params;
      test_params.strategy = variant.strategy;
      test_params.coop_width = variant.coop_width;
      test_params.fx_subgroup = variant.fx_subgroup;
      const RunOutput out_1 = run_strategy(ctx, test_params, initial, 1);
      all_ok &= check_match("strategy_1step", test_params, out_1.state,
                            ref_1.state, out_1.max_mass_rel_err, kTol1Step);

      const RunOutput out_200 = run_strategy(ctx, test_params, initial, 200);
      all_ok &=
          check_match("strategy_200step", test_params, out_200.state,
                      ref_200.state, out_200.max_mass_rel_err,
                      variant.strategy == Strategy::SAtomFx ? kTol200StepsFx
                                                            : kTol200Steps);
    }

    all_ok &= check_3level_scan(ctx, kernel);
    if (ctx.subgroup_merge()) {
      all_ok &= check_fx_bitwise(ctx, kernel);
    }
  }

  for (const Strategy strategy :
       {Strategy::GLink, Strategy::GCoop, Strategy::GCser}) {
    all_ok &= check_fused_grids(ctx, strategy);
  }
  if (has_satom) {
    all_ok &= check_fused_grids(ctx, Strategy::SAtom);
  }
  all_ok &= check_fx_overflow_detected(ctx);
  if (ctx.subgroup_merge()) {
    all_ok &= check_fx_fused_bitwise(ctx);
  }
  return all_ok;
}

}  // namespace ckmpm
