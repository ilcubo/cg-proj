#include "gpu/timer.hpp"

#include "gpu/context.hpp"

#include <array>
#include <format>
#include <stdexcept>

namespace ckmpm {

double ticks_to_ms(uint64_t begin, uint64_t end, double period_ns,
                   uint32_t valid_bits) {
  const uint64_t mask =
      valid_bits >= 64 ? ~uint64_t{0} : (uint64_t{1} << valid_bits) - 1;
  const uint64_t ticks =
      ((end & mask) - (begin & mask)) & mask;  // modular: survives one wrap
  return static_cast<double>(ticks) * period_ns * 1e-6;
}

GpuTimer::GpuTimer(GpuContext& context, uint32_t max_scopes)
    : device_(context.device()),
      max_scopes_(max_scopes),
      period_ns_(context.timestamp_period_ns()),
      valid_bits_(context.timestamp_valid_bits()),
      labels_(context.debug_labels()) {
  if (max_scopes_ == 0) {
    throw std::invalid_argument("GpuTimer: max_scopes must be > 0");
  }
  VkQueryPoolCreateInfo info{};
  info.sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO;
  info.queryType = VK_QUERY_TYPE_TIMESTAMP;
  info.queryCount = 2 * max_scopes_;
  if (const VkResult r = vkCreateQueryPool(device_, &info, nullptr, &pool_);
      r != VK_SUCCESS) {
    throw std::runtime_error(
        std::format("vkCreateQueryPool failed ({})", vk_result_name(r)));
  }
  // hostQueryReset: the pool starts in a defined (unavailable) state before its
  // first use.
  vkResetQueryPool(device_, pool_, 0, info.queryCount);
  scopes_.reserve(max_scopes_);
}

GpuTimer::~GpuTimer() {
  if (pool_ != VK_NULL_HANDLE) {
    vkDestroyQueryPool(device_, pool_, nullptr);
  }
}

void GpuTimer::reset(VkCommandBuffer cmd) {
  vkCmdResetQueryPool(cmd, pool_, 0, 2 * max_scopes_);
  scopes_.clear();
}

uint32_t GpuTimer::begin(VkCommandBuffer cmd, std::string_view name) {
  if (scopes_.size() >= max_scopes_) {
    throw std::length_error(std::format(
        "GpuTimer: more than {} scopes (at '{}')", max_scopes_, name));
  }
  const auto scope = static_cast<uint32_t>(scopes_.size());
  scopes_.push_back({.name = std::string(name), .ended = false});
  if (labels_) {
    VkDebugUtilsLabelEXT label{};
    label.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT;
    label.pLabelName = scopes_.back().name.c_str();
    vkCmdBeginDebugUtilsLabelEXT(cmd, &label);
  }
  vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pool_,
                       2 * scope);
  return scope;
}

void GpuTimer::end(VkCommandBuffer cmd, uint32_t scope) {
  if (scope >= scopes_.size() || scopes_[scope].ended) {
    throw std::logic_error(
        std::format("GpuTimer: end() on invalid or ended scope {}", scope));
  }
  vkCmdWriteTimestamp2(cmd, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT, pool_,
                       (2 * scope) + 1);
  if (labels_) {
    vkCmdEndDebugUtilsLabelEXT(cmd);
  }
  scopes_[scope].ended = true;
}

std::vector<TimedScope> GpuTimer::resolve() {
  std::vector<TimedScope> out;
  out.reserve(scopes_.size());
  for (uint32_t i = 0; i < scopes_.size(); ++i) {
    if (!scopes_[i].ended) {
      continue;  // WAIT_BIT on a never-written query would block forever
    }
    std::array<uint64_t, 2> ticks{};
    const VkResult r = vkGetQueryPoolResults(
        device_, pool_, 2 * i, 2, sizeof(ticks), ticks.data(), sizeof(uint64_t),
        VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
    if (r != VK_SUCCESS) {
      throw std::runtime_error(
          std::format("vkGetQueryPoolResults failed ({})", vk_result_name(r)));
    }
    out.push_back(
        {.name = scopes_[i].name,
         .ms = ticks_to_ms(ticks[0], ticks[1], period_ns_, valid_bits_)});
  }
  return out;
}

}  // namespace ckmpm
