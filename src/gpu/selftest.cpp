#include "gpu/selftest.hpp"

#include "gpu/barrier.hpp"
#include "gpu/buffer.hpp"
#include "gpu/commands.hpp"
#include "gpu/compute.hpp"
#include "gpu/context.hpp"
#include "gpu/timer.hpp"

#include <ckmpm/shaders.hpp>

#include <array>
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
  try {
    const auto [bad, ms] = run_fill(gpu);
    wrong = bad;
    std::println("selftest_fill ms: {:.4f}", ms);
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
  if (errors != 0) {
    std::println(stderr, "selftest: FAIL ({} validation errors)", errors);
    return 1;
  }
  std::println("selftest: PASS ({} values)", kCount);
  return 0;
}

}  // namespace ckmpm
