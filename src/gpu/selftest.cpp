#include "gpu/selftest.hpp"

#include "gpu/barrier.hpp"
#include "gpu/buffer.hpp"
#include "gpu/commands.hpp"
#include "gpu/compute.hpp"
#include "gpu/context.hpp"
#include "gpu/timer.hpp"
#include "sim/cpu_stub.hpp"
#include "sim/gpu_simulator.hpp"
#include "sim/metrics.hpp"
#include "sim/scene.hpp"
#include "sim/sim_params.hpp"

#include <ckmpm/shaders.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <format>
#include <print>
#include <utility>

namespace ckmpm {

namespace {

constexpr uint32_t kCount = 1'048'576;
constexpr VkDeviceSize kBytes = VkDeviceSize{kCount} * sizeof(uint32_t);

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

// Runs the default "block" scene for kSimCheckSteps substeps on the GPU and
// with the CPU stub, and compares them (spec section 8 tolerances). Long
// enough for the block to land on the floor wall. Returns true on success.
constexpr uint32_t kSimCheckSteps = 600;

// A NaN position must end on the lower wall after one substep, as in
// cpu_stub_step (never indexes or draws outside the domain).
bool run_nan_clamp_check(GpuContext& ctx, const SimParams& params,
                         const Derived& derived) {
  ParticleState state = ParticleState::with_count(1);
  state.x[0] = {std::nan(""), 0.5, 0.5};
  const auto sim = GpuSimulator::create(ctx, params, state);
  OneShot one_shot(ctx);
  one_shot.run([&](VkCommandBuffer cmd) { sim->record(cmd, nullptr, 1); });
  const ParticleState out = sim->download();
  const bool ok =
      out.x[0].x == static_cast<double>(static_cast<float>(derived.wall_lo)) &&
      out.v[0].x == 0.0;
  std::println("nan_clamp_check: x = {} ({})", out.x[0].x, ok ? "ok" : "FAIL");
  return ok;
}

bool run_sim_check(GpuContext& ctx) {
  const SimParams params{};
  const Derived derived = derive(params);
  ParticleState reference = make_scene(params, "block");
  const auto sim = GpuSimulator::create(ctx, params, reference);
  OneShot one_shot(ctx);
  one_shot.run(
      [&](VkCommandBuffer cmd) { sim->record(cmd, nullptr, kSimCheckSteps); });
  sim->advance_counters(kSimCheckSteps);
  const ParticleState gpu_state = sim->download();
  for (uint32_t i = 0; i < kSimCheckSteps; ++i) {
    cpu_stub_step(reference, params, derived);
  }
  const Errors errors = compare(gpu_state, reference, params.domain,
                                velocity_scale(params, derived));
  const Validity validity = check_validity(gpu_state);
  std::println("sim_check: pos={:.3e} vel={:.3e} F={:.3e} steps={}",
               errors.pos_rmse_norm, errors.vel_rel_l2, errors.F_rel_fro,
               gpu_state.step);
  const bool ok = within(errors, kTolerance) && validity.finite &&
                  validity.min_det_F > 0.0 && gpu_state.step == kSimCheckSteps;
  if (!ok) {
    std::println(stderr, "selftest: sim_check out of tolerance or invalid");
  }
  return ok && run_nan_clamp_check(ctx, params, derived);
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
    sim_ok = run_sim_check(gpu);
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
    std::println(stderr, "selftest: FAIL (sim_check)");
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
