#pragma once

#include "gpu/context.hpp"

#include <format>
#include <stdexcept>

namespace ckmpm {

// Throws std::runtime_error "<what> failed (<VkResult name>)" unless r is
// VK_SUCCESS.
inline void vk_check(VkResult r, const char* what) {
  if (r != VK_SUCCESS) {
    throw std::runtime_error(
        std::format("{} failed ({})", what, vk_result_name(r)));
  }
}

}  // namespace ckmpm
