#pragma once

// volk must come first: it defines VK_NO_PROTOTYPES and the global function
// pointers.
#include <volk.h>

#include <vk_mem_alloc.h>

#include <array>
#include <atomic>
#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>

struct SDL_Window;

namespace ckmpm {

// Short name of a VkResult, e.g. "VK_ERROR_INCOMPATIBLE_DRIVER" (numeric for
// unknown codes).
std::string vk_result_name(VkResult result);

struct GpuContextDesc {
  bool enable_validation =
      false;  // ask for VK_LAYER_KHRONOS_validation (+ sync validation)
  bool require_validation =
      false;              // missing layers is an error instead of a warning
  bool headless = false;  // no surface, no presentation extensions
  std::optional<std::string>
      adapter_substring;  // case-insensitive device-name match
  // Created with SDL_WINDOW_VULKAN; ignored if headless. The context owns the
  // surface made from it, so destroy the GpuContext BEFORE SDL_DestroyWindow.
  SDL_Window* window = nullptr;
};

// Owns the Vulkan instance, the logical device (Vulkan 1.3 with
// synchronization2, dynamicRendering and hostQueryReset), one graphics+compute
// queue with timestamp support, and the VMA allocator. Function pointers are
// loaded through volk.
class GpuContext {
 public:
  static std::expected<std::unique_ptr<GpuContext>, std::string> create(
      const GpuContextDesc& desc);

  ~GpuContext();
  GpuContext(const GpuContext&) = delete;
  GpuContext& operator=(const GpuContext&) = delete;

  [[nodiscard]] VkInstance instance() const { return instance_; }
  [[nodiscard]] VkPhysicalDevice physical_device() const {
    return physical_device_;
  }
  [[nodiscard]] VkDevice device() const { return device_; }
  [[nodiscard]] VmaAllocator allocator() const { return allocator_; }
  [[nodiscard]] VkQueue queue() const { return queue_; }
  [[nodiscard]] uint32_t queue_family() const { return queue_family_; }
  [[nodiscard]] VkSurfaceKHR surface() const {
    return surface_;
  }  // VK_NULL_HANDLE when headless
  [[nodiscard]] double timestamp_period_ns() const {
    return timestamp_period_ns_;
  }
  [[nodiscard]] uint32_t timestamp_valid_bits() const {
    return timestamp_valid_bits_;
  }
  // maxComputeWorkGroupCount[0]: workgroups one 1D dispatch can launch.
  [[nodiscard]] uint32_t max_compute_groups_x() const {
    return max_compute_groups_[0];
  }
  [[nodiscard]] std::array<uint32_t, 3> max_compute_groups() const {
    return max_compute_groups_;
  }
  [[nodiscard]] bool float32_atomic_add() const { return float32_atomic_add_; }
  // Compute shaders have the subgroup basic, ballot, arithmetic and
  // shuffle-relative operations (S-atom-fx subgroup merge).
  [[nodiscard]] bool subgroup_merge() const { return subgroup_merge_; }
  // Give the simulation grid its own VkDeviceMemory (NVIDIA only; measured
  // both ways in docs/methods/gpu-memory.md).
  [[nodiscard]] bool dedicated_grid() const { return dedicated_grid_; }
  [[nodiscard]] const std::string& device_name() const { return device_name_; }
  [[nodiscard]] const std::string& driver_info() const { return driver_info_; }
  [[nodiscard]] bool validation_enabled() const { return validation_enabled_; }
  // VK_EXT_debug_utils is on, so passes can be named with debug labels
  // (shown by RenderDoc and in validation messages).
  [[nodiscard]] bool debug_labels() const { return debug_labels_; }
  [[nodiscard]] uint32_t validation_error_count() const {
    return validation_errors_.load();
  }

 private:
  GpuContext() = default;

  static VKAPI_ATTR VkBool32 VKAPI_CALL
  debug_callback(VkDebugUtilsMessageSeverityFlagBitsEXT severity,
                 VkDebugUtilsMessageTypeFlagsEXT types,
                 const VkDebugUtilsMessengerCallbackDataEXT* data, void* user);

  VkInstance instance_ = VK_NULL_HANDLE;
  VkDebugUtilsMessengerEXT messenger_ = VK_NULL_HANDLE;
  VkSurfaceKHR surface_ = VK_NULL_HANDLE;
  VkPhysicalDevice physical_device_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  VmaAllocator allocator_ = VK_NULL_HANDLE;
  VkQueue queue_ = VK_NULL_HANDLE;
  uint32_t queue_family_ = 0;
  double timestamp_period_ns_ = 0.0;
  uint32_t timestamp_valid_bits_ = 0;
  std::array<uint32_t, 3> max_compute_groups_{0, 0, 0};
  bool float32_atomic_add_ = false;
  bool subgroup_merge_ = false;
  bool dedicated_grid_ = false;
  std::string device_name_;
  std::string driver_info_;
  bool validation_enabled_ = false;
  bool debug_labels_ = false;
  std::atomic<uint32_t> validation_errors_{0};
};

}  // namespace ckmpm
