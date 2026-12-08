#include "gpu/selftest.hpp"

#include "gpu/barrier.hpp"
#include "gpu/buffer.hpp"
#include "gpu/commands.hpp"
#include "gpu/compute.hpp"
#include "gpu/context.hpp"
#include "gpu/selftest_strategies.hpp"
#include "gpu/timer.hpp"
#include "sim/cpu_reference.hpp"
#include "sim/gpu_simulator.hpp"
#include "sim/metrics.hpp"
#include "sim/scene.hpp"
#include "sim/sim_params.hpp"
#include "sim/strategy_select.hpp"
#include "viewer/frame_recorder.hpp"
#include "viewer/point_renderer.hpp"

#include <ckmpm/shaders.hpp>
#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <limits>
#include <print>
#include <string_view>
#include <utility>
#include <vector>

namespace ckmpm {

namespace {

constexpr uint32_t kCount = 1'048'576;
constexpr VkDeviceSize kBytes = VkDeviceSize{kCount} * sizeof(uint32_t);
constexpr uint32_t kSelftestBatch = 64;

// Returns the number of wrong elements and the "selftest_fill" time in ms.
std::pair<uint32_t, double> run_fill(GpuContext& ctx) {
  const Buffer gpu =
      Buffer::device_local(ctx, kBytes, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT);
  const Buffer readback =
      Buffer::host_visible(ctx, kBytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT);

  const std::array bindings{BindingDesc{
      .binding = 0, .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, .buffer = &gpu}};
  const DescriptorSet set(ctx, bindings);
  const ComputePipeline pipeline(ctx, shaders::selftest_comp, set.layout(),
                                 sizeof(uint32_t));

  GpuTimer timer(ctx, 1);
  OneShot one_shot(ctx);
  one_shot.run([&](VkCommandBuffer cmd) {
    timer.reset(cmd);
    const uint32_t scope = timer.begin(cmd, "selftest_fill");
    const uint32_t count = kCount;
    pipeline.dispatch(cmd, set.set(), &count, groups_for(kCount));
    timer.end(cmd, scope);

    compute_to_transfer(cmd);
    const VkBufferCopy region{.srcOffset = 0, .dstOffset = 0, .size = kBytes};
    vkCmdCopyBuffer(cmd, gpu.handle(), readback.handle(), 1, &region);
    transfer_to_host(cmd);
  });

  readback.invalidate();
  const auto* values = static_cast<const uint32_t*>(readback.mapped());
  uint32_t wrong = 0;
  for (uint32_t i = 0; i < kCount; ++i) {
    if (values[i] != 2U * i) {
      if (wrong < 5) {
        std::println(stderr, "selftest: out[{}] = {}, expected {}", i,
                     values[i], 2U * i);
      }
      ++wrong;
    }
  }

  double ms = 0.0;
  for (const auto& t : timer.resolve()) {
    if (t.name == "selftest_fill") {
      ms = t.ms;
    }
  }
  return {wrong, ms};
}

std::string_view kernel_label(Kernel k) {
  return k == Kernel::Compact ? "ck" : "q";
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

uint32_t free_fall_steps(const ParticleState& initial, const SimParams& params,
                         const Derived& derived) {
  double min_y = std::numeric_limits<double>::infinity();
  for (const auto& x : initial.x) {
    min_y = std::min(min_y, x.y);
  }
  // Keep every particle >= 3*dx clear of the floor wall so stencil nodes stay
  // strictly above the wall plane.
  const double fall_dist = min_y - (derived.wall_lo + (3.0 * derived.dx));
  const double g_mag = std::abs(params.gravity.y);
  const double dt = derived.dt;
  uint32_t k = 0;
  while (0.5 * g_mag * dt * dt * static_cast<double>(k + 1) *
             static_cast<double>(k + 2) <
         fall_dist) {
    ++k;
  }
  return std::max(k, 1U);
}

bool check_free_fall(GpuContext& ctx, Kernel kernel) {
  SimParams params{};
  params.cells = 15;
  params.kernel = kernel;
  const Derived derived = derive(params);
  ParticleState reference = make_scene(params, "block");
  const uint32_t steps = free_fall_steps(reference, params, derived);

  const auto sim = GpuSimulator::create(ctx, params, reference);
  run_steps(ctx, *sim, steps);
  const ParticleState gpu_state = sim->download();

  CpuReference cpu(params);
  cpu.run(reference, steps);
  const Errors errors = compare(gpu_state, reference, params.domain,
                                velocity_scale(params, derived));
  const Validity validity = check_validity(gpu_state);
  const bool ok = within(errors, kTolerance) && validity.finite &&
                  validity.min_det_F > 0.0 && gpu_state.step == steps;
  std::println("free_fall[{}]: pos={:.3e} vel={:.3e} F={:.3e} steps={} ({})",
               kernel_label(kernel), errors.pos_rmse_norm, errors.vel_rel_l2,
               errors.F_rel_fro, gpu_state.step, ok ? "PASS" : "FAIL");
  return ok;
}

bool check_reference_drop(GpuContext& ctx, Kernel kernel) {
  constexpr uint32_t kSteps = 400;
  SimParams params{};
  params.cells = 15;
  params.kernel = kernel;
  const Derived derived = derive(params);
  ParticleState reference = make_scene(params, "block");

  const auto sim = GpuSimulator::create(ctx, params, reference);
  run_steps(ctx, *sim, kSteps);
  const ParticleState gpu_state = sim->download();
  const SimCounters counters = sim->download_counters();

  CpuReference cpu(params);
  cpu.run(reference, kSteps);
  const Errors errors = compare(gpu_state, reference, params.domain,
                                velocity_scale(params, derived));
  const Validity validity = check_validity(gpu_state);
  const bool ok = within(errors, kTolerance) && validity.finite &&
                  validity.min_det_F > 0.0 && gpu_state.step == kSteps &&
                  counters.clamps == 0 && counters.invalid_j == 0;
  std::println(
      "reference_drop[{}]: pos={:.3e} vel={:.3e} F={:.3e} min_det_F={:.4f} "
      "clamps={} steps={} ({})",
      kernel_label(kernel), errors.pos_rmse_norm, errors.vel_rel_l2,
      errors.F_rel_fro, validity.min_det_F, counters.clamps, gpu_state.step,
      ok ? "PASS" : "FAIL");
  return ok;
}

bool check_rest(GpuContext& ctx, Kernel kernel) {
  constexpr uint32_t kSteps = 200;
  SimParams params{};
  params.kernel = kernel;
  params.gravity = {0.0, 0.0, 0.0};
  const ParticleState initial = make_scene(params, "block");
  const auto sim = GpuSimulator::create(ctx, params, initial);
  run_steps(ctx, *sim, kSteps);
  const ParticleState out = sim->download();
  const Validity validity = check_validity(out);

  double max_v = 0.0;
  double max_dx = 0.0;
  for (size_t p = 0; p < out.size(); ++p) {
    max_v = std::max(max_v, glm::length(out.v[p]));
    max_dx = std::max(max_dx, glm::length(out.x[p] - initial.x[p]));
  }
  const bool ok = validity.finite && validity.min_det_F > 0.0 && max_v < 1e-5 &&
                  max_dx < 1e-6 * params.domain;
  std::println("rest[{}]: max_v={:.3e} max_dx={:.3e} ({})",
               kernel_label(kernel), max_v, max_dx, ok ? "PASS" : "FAIL");
  return ok;
}

bool check_mass(GpuContext& ctx, Kernel kernel) {
  constexpr uint32_t kSteps = 10;
  SimParams params{};
  params.kernel = kernel;
  const Derived derived = derive(params);
  const ParticleState initial = make_scene(params, "block");
  const auto sim = GpuSimulator::create(ctx, params, initial);
  run_steps(ctx, *sim, kSteps);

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
  const bool ok = std::isfinite(max_rel_err) && max_rel_err < 1e-5;
  std::println("mass[{}]: max_rel_err={:.3e} ({})", kernel_label(kernel),
               max_rel_err, ok ? "PASS" : "FAIL");
  return ok;
}

bool check_drop(GpuContext& ctx, Kernel kernel) {
  constexpr uint32_t kSteps = 2000;
  SimParams params{};
  params.kernel = kernel;
  const Derived derived = derive(params);
  const ParticleState initial = make_scene(params, "block");

  double min_y0 = std::numeric_limits<double>::infinity();
  double max_y0 = -std::numeric_limits<double>::infinity();
  for (const auto& x : initial.x) {
    min_y0 = std::min(min_y0, x.y);
    max_y0 = std::max(max_y0, x.y);
  }
  const double initial_height = max_y0 - min_y0;

  const auto sim = GpuSimulator::create(ctx, params, initial);
  run_steps(ctx, *sim, kSteps);
  const ParticleState out = sim->download();
  const SimCounters counters = sim->download_counters();
  const Validity validity = check_validity(out);

  // Particles must stay within one cell of the nominal slip walls (well inside
  // the [dx, L - dx] safety bound) with zero G2P safety clamps.
  const auto lo =
      static_cast<double>(static_cast<float>(derived.wall_lo - derived.dx));
  const auto hi =
      static_cast<double>(static_cast<float>(derived.wall_hi + derived.dx));
  bool in_bounds = true;
  double min_y = std::numeric_limits<double>::infinity();
  double max_y = -std::numeric_limits<double>::infinity();
  for (const auto& x : out.x) {
    for (int a = 0; a < 3; ++a) {
      if (!(x[a] >= lo) || !(x[a] <= hi)) {
        in_bounds = false;
      }
    }
    min_y = std::min(min_y, x.y);
    max_y = std::max(max_y, x.y);
  }
  const double height_ratio = (max_y - min_y) / initial_height;
  const bool ok = validity.finite && validity.min_det_F > 0.0 && in_bounds &&
                  counters.clamps == 0 && counters.invalid_j == 0 &&
                  height_ratio >= 0.5;
  std::println(
      "drop[{}]: min_det_F={:.4f} height_ratio={:.3f} in_bounds={} clamps={} "
      "invalid_j={} ({})",
      kernel_label(kernel), validity.min_det_F, height_ratio, in_bounds,
      counters.clamps, counters.invalid_j, ok ? "PASS" : "FAIL");
  return ok;
}

bool check_pin(GpuContext& ctx, Kernel kernel) {
  constexpr uint32_t kSteps = 500;
  SimParams params{};
  params.kernel = kernel;
  params.pin_x = 0.5 * params.domain;
  const Derived derived = derive(params);
  const ParticleState initial = make_scene(params, "block");
  const auto sim = GpuSimulator::create(ctx, params, initial);
  run_steps(ctx, *sim, kSteps);
  const ParticleState out = sim->download();
  const Validity validity = check_validity(out);

  size_t left_count = 0;
  size_t right_count = 0;
  double max_left_disp = 0.0;
  double max_right_disp = 0.0;
  for (size_t p = 0; p < out.size(); ++p) {
    const double disp = glm::length(out.x[p] - initial.x[p]);
    if (initial.x[p].x < *params.pin_x - (2.0 * derived.dx)) {
      ++left_count;
      max_left_disp = std::max(max_left_disp, disp);
    } else if (initial.x[p].x > *params.pin_x + (2.0 * derived.dx)) {
      ++right_count;
      max_right_disp = std::max(max_right_disp, disp);
    }
  }
  const bool ok = validity.finite && validity.min_det_F > 0.0 &&
                  left_count > 0 && max_left_disp < 1e-4 * params.domain &&
                  right_count > 0 && max_right_disp > 1e-3 * params.domain;
  std::println("pin[{}]: max_left_disp={:.3e} max_right_disp={:.3e} ({})",
               kernel_label(kernel), max_left_disp, max_right_disp,
               ok ? "PASS" : "FAIL");
  return ok;
}

// --strategy select: one probe per candidate, a winner among them, and the
// winner's simulator reset to the initial state and still stepping.
bool check_select(GpuContext& ctx) {
  const SimParams params{};
  const ParticleState initial = make_scene(params, "block");
  StrategySelection sel = select_strategy(ctx, params, initial);
  const auto candidates =
      selection_candidates(ctx.float32_atomic_add(), ctx.subgroup_merge());
  bool winner_is_candidate = false;
  bool probes_finite = sel.probes.size() == candidates.size();
  for (size_t i = 0; i < sel.probes.size() && probes_finite; ++i) {
    const StrategyProbe& probe = sel.probes[i];
    probes_finite = std::isfinite(probe.ms_per_substep) &&
                    probe.ms_per_substep > 0.0 && probe.rounds >= 1 &&
                    probe.choice.strategy == candidates[i].strategy &&
                    probe.choice.coop_width == candidates[i].coop_width &&
                    probe.choice.fx_subgroup == candidates[i].fx_subgroup;
    winner_is_candidate |= probe.choice.strategy == sel.choice.strategy &&
                           probe.choice.coop_width == sel.choice.coop_width &&
                           probe.choice.fx_subgroup == sel.choice.fx_subgroup;
  }
  const ParticleState reset = sel.sim->download();
  const bool is_reset = reset.step == 0 && reset.x == initial.x;
  run_steps(ctx, *sel.sim, 4);
  const Validity validity = check_validity(sel.sim->download());
  const bool ok = probes_finite && winner_is_candidate && is_reset &&
                  validity.finite && sel.gpu_ms > 0.0;
  std::println(
      "select: chose {} (width {}, fx_subgroup {}), {} probes, reset={} "
      "gpu_ms={:.1f} ({})",
      static_cast<int>(sel.choice.strategy), sel.choice.coop_width,
      sel.choice.fx_subgroup, sel.probes.size(), is_reset, sel.gpu_ms,
      ok ? "PASS" : "FAIL");
  return ok;
}

// --record path: one offscreen frame of the block scene after a few steps.
// The corner pixel must be the clear colour (UNORM, so 0.08 -> byte 20 etc.)
// and some pixels (particles, wall box) must differ from it.
bool check_record(GpuContext& ctx) {
  constexpr uint32_t kWidth = 160;
  constexpr uint32_t kHeight = 90;
  const SimParams params{};
  const ParticleState initial = make_scene(params, "block");
  const auto sim = GpuSimulator::create(ctx, params, initial);
  run_steps(ctx, *sim, 16);
  FrameRecorder recorder(ctx, *sim, kWidth, kHeight);
  const std::vector<uint8_t> rgba = recorder.render();

  std::array<int, 3> clear{};
  for (size_t c = 0; c < 3; ++c) {
    clear.at(c) =
        static_cast<int>(std::lround(kClearColor.float32[c] * 255.0F));
  }
  const auto is_clear = [&](size_t px) {
    for (size_t c = 0; c < 3; ++c) {
      if (std::abs(static_cast<int>(rgba[(4 * px) + c]) - clear.at(c)) > 1) {
        return false;
      }
    }
    return true;
  };
  size_t drawn = 0;
  for (size_t px = 0; px < size_t{kWidth} * kHeight; ++px) {
    drawn += is_clear(px) ? 0U : 1U;
  }
  const bool ok =
      rgba.size() == size_t{kWidth} * kHeight * 4 && is_clear(0) && drawn > 100;
  std::println("record: drawn_pixels={} corner_is_clear={} ({})", drawn,
               is_clear(0), ok ? "PASS" : "FAIL");
  return ok;
}

// A NaN position must end on the lower safety bound (dx) with zeroed velocity
// after one substep (never indexes or draws outside the domain).
bool check_nan_clamp(GpuContext& ctx, Kernel kernel) {
  SimParams params{};
  params.kernel = kernel;
  const Derived derived = derive(params);
  ParticleState state = ParticleState::with_count(1);
  state.x[0] = {std::nan(""), 0.5, 0.5};
  const auto sim = GpuSimulator::create(ctx, params, state);
  OneShot one_shot(ctx);
  one_shot.run([&](VkCommandBuffer cmd) { sim->record(cmd, nullptr, 1); });
  const ParticleState out = sim->download();
  const SimCounters counters = sim->download_counters();
  const bool ok =
      out.x[0].x == static_cast<double>(static_cast<float>(derived.dx)) &&
      out.v[0].x == 0.0 && counters.clamps == 1U;
  std::println("nan_clamp[{}]: x = {} clamps = {} ({})", kernel_label(kernel),
               out.x[0].x, counters.clamps, ok ? "PASS" : "FAIL");
  return ok;
}

bool run_sim_checks(GpuContext& ctx) {
  bool all_ok = true;
  for (const Kernel k : {Kernel::Quadratic, Kernel::Compact}) {
    all_ok &= check_free_fall(ctx, k);
    all_ok &= check_reference_drop(ctx, k);
    all_ok &= check_rest(ctx, k);
    all_ok &= check_mass(ctx, k);
    all_ok &= check_drop(ctx, k);
    all_ok &= check_pin(ctx, k);
    all_ok &= check_nan_clamp(ctx, k);
  }
  all_ok &= check_select(ctx);
  all_ok &= check_record(ctx);
  all_ok &= run_strategy_checks(ctx);
  return all_ok;
}

}  // namespace

int run_selftest(const Options& options) {
#ifdef NDEBUG
  constexpr bool debug_build = false;
#else
  constexpr bool debug_build = true;
#endif
  GpuContextDesc desc{};
  desc.enable_validation = debug_build || options.require_validation;
  desc.require_validation = options.require_validation;
  desc.headless = true;
  desc.adapter_substring = options.adapter;

  auto ctx = GpuContext::create(desc);
  if (!ctx) {
    std::println(stderr, "ckmpm: {}", ctx.error());
    return 3;
  }
  GpuContext& gpu = **ctx;
  std::println("device: {}", gpu.device_name());
  std::println("driver: {}", gpu.driver_info());

  uint32_t wrong = 0;
  bool sim_ok = false;
  try {
    const auto [bad, ms] = run_fill(gpu);
    wrong = bad;
    std::println("selftest_fill ms: {:.4f}", ms);
    sim_ok = run_sim_checks(gpu);
  } catch (const std::exception& e) {
    std::println(stderr, "selftest: {}", e.what());
    return 1;
  }
  vkDeviceWaitIdle(gpu.device());

  const uint32_t errors = gpu.validation_error_count();
  std::println("validation: {}", gpu.validation_enabled()
                                     ? "on (with synchronization validation)"
                                     : "off");
  std::println("validation errors: {}", errors);
  if (wrong != 0) {
    std::println(stderr, "selftest: FAIL ({} of {} values wrong)", wrong,
                 kCount);
    return 1;
  }
  if (!sim_ok) {
    std::println(stderr, "selftest: FAIL (sim_checks)");
    return 1;
  }
  if (errors != 0) {
    std::println(stderr, "selftest: FAIL ({} validation errors)", errors);
    return 1;
  }
  std::println("selftest: PASS ({} values)", kCount);
  return 0;
}

}  // namespace ckmpm
