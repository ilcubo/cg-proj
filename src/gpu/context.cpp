#include "gpu/context.hpp"

#include <SDL3/SDL_vulkan.h>
#include <VkBootstrap.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <format>
#include <print>
#include <vector>

namespace ckmpm {

std::string vk_result_name(VkResult result) {
  switch (result) {
#define CKMPM_CASE(x) \
  case x:             \
    return #x;
    CKMPM_CASE(VK_SUCCESS)
    CKMPM_CASE(VK_NOT_READY)
    CKMPM_CASE(VK_TIMEOUT)
    CKMPM_CASE(VK_INCOMPLETE)
    CKMPM_CASE(VK_ERROR_OUT_OF_HOST_MEMORY)
    CKMPM_CASE(VK_ERROR_OUT_OF_DEVICE_MEMORY)
    CKMPM_CASE(VK_ERROR_INITIALIZATION_FAILED)
    CKMPM_CASE(VK_ERROR_DEVICE_LOST)
    CKMPM_CASE(VK_ERROR_MEMORY_MAP_FAILED)
    CKMPM_CASE(VK_ERROR_LAYER_NOT_PRESENT)
    CKMPM_CASE(VK_ERROR_EXTENSION_NOT_PRESENT)
    CKMPM_CASE(VK_ERROR_FEATURE_NOT_PRESENT)
    CKMPM_CASE(VK_ERROR_INCOMPATIBLE_DRIVER)
    CKMPM_CASE(VK_ERROR_TOO_MANY_OBJECTS)
    CKMPM_CASE(VK_ERROR_FORMAT_NOT_SUPPORTED)
    CKMPM_CASE(VK_ERROR_UNKNOWN)
    CKMPM_CASE(VK_ERROR_SURFACE_LOST_KHR)
#undef CKMPM_CASE
    default:
      return std::format("VkResult({})", static_cast<int>(result));
  }
}

namespace {

std::string lowercase(std::string_view s) {
  std::string out(s);
  std::ranges::transform(out, out.begin(), [](char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  });
  return out;
}

std::string vkb_error(std::string_view what, const vkb::Error& error) {
  std::string msg = std::format("{}: {}", what, error.type.message());
  if (error.vk_result != VK_SUCCESS) {
    msg += std::format(" ({})", vk_result_name(error.vk_result));
  }
  for (const auto& reason : error.detailed_failure_reasons) {
    msg += "; " + reason;
  }
  return msg;
}

// Lower is better: discrete > integrated > virtual > CPU > other.
int device_type_rank(VkPhysicalDeviceType type) {
  switch (type) {
    case VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU:
      return 0;
    case VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU:
      return 1;
    case VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU:
      return 2;
    case VK_PHYSICAL_DEVICE_TYPE_CPU:
      return 3;
    default:
      return 4;
  }
}

// First queue family with graphics + compute, timestamps, and (if a surface is
// given) present support.
std::optional<uint32_t> find_queue_family(VkPhysicalDevice device,
                                          VkSurfaceKHR surface) {
  uint32_t count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
  std::vector<VkQueueFamilyProperties> families(count);
  vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());
  constexpr VkQueueFlags wanted = VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT;
  for (uint32_t i = 0; i < count; ++i) {
    if ((families[i].queueFlags & wanted) != wanted ||
        families[i].timestampValidBits == 0) {
      continue;
    }
    if (surface != VK_NULL_HANDLE) {
      VkBool32 present = VK_FALSE;
      if (vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &present) !=
              VK_SUCCESS ||
          present == VK_FALSE) {
        continue;
      }
    }
    return i;
  }
  return std::nullopt;
}

}  // namespace

VKAPI_ATTR VkBool32 VKAPI_CALL GpuContext::debug_callback(
    VkDebugUtilsMessageSeverityFlagBitsEXT severity,
    VkDebugUtilsMessageTypeFlagsEXT types,
    const VkDebugUtilsMessengerCallbackDataEXT* data, void* user) {
  auto* self = static_cast<GpuContext*>(user);
  // While vkCreateInstance runs, general (loader) messages only repeat the
  // failure that create() reports itself, e.g. "Found no drivers!". Keep
  // validation messages.
  if (self != nullptr && self->instance_ == VK_NULL_HANDLE &&
      (types & VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT) == 0) {
    return VK_FALSE;
  }
  const bool is_error =
      (severity & VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT) != 0;
  if (is_error && self != nullptr) {
    self->validation_errors_.fetch_add(1);
  }
  std::println(stderr, "[vulkan {}] {}", is_error ? "error" : "warning",
               data != nullptr && data->pMessage != nullptr ? data->pMessage
                                                            : "(no message)");
  return VK_FALSE;
}

std::expected<std::unique_ptr<GpuContext>, std::string> GpuContext::create(
    const GpuContextDesc& desc) {
  if (const VkResult r = volkInitialize(); r != VK_SUCCESS) {
    return std::unexpected(
        std::format("Vulkan loader not found ({})", vk_result_name(r)));
  }

  std::unique_ptr<GpuContext> ctx(new GpuContext());

  auto system = vkb::SystemInfo::get_system_info(vkGetInstanceProcAddr);
  if (!system) {
    return std::unexpected(
        vkb_error("cannot query Vulkan instance info", system.full_error()));
  }

  const bool want_validation =
      desc.enable_validation || desc.require_validation;
  const bool use_validation =
      want_validation && system->validation_layers_available;
  if (want_validation && !use_validation) {
    if (desc.require_validation) {
      return std::unexpected(
          std::string("validation required (--require-validation) but "
                      "VK_LAYER_KHRONOS_validation is not available"));
    }
    std::println(stderr,
                 "ckmpm: warning: Vulkan validation layers not found; running "
                 "without validation");
  }

  vkb::InstanceBuilder instance_builder(vkGetInstanceProcAddr);
  instance_builder.set_app_name("ckmpm")
      .set_engine_name("ckmpm")
      .require_api_version(1, 3, 0)
      .set_headless(true);  // window extensions come from SDL below, not
                            // vk-bootstrap's guess
  if (use_validation) {
    instance_builder.enable_validation_layers(true)
        .add_validation_feature_enable(
            VK_VALIDATION_FEATURE_ENABLE_SYNCHRONIZATION_VALIDATION_EXT);
    if (system->is_extension_available(
            VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME)) {
      instance_builder.enable_extension(
          VK_EXT_VALIDATION_FEATURES_EXTENSION_NAME);
    }
    if (system->debug_utils_available) {
      instance_builder.set_debug_callback(&GpuContext::debug_callback)
          .set_debug_callback_user_data_pointer(ctx.get())
          .set_debug_messenger_severity(
              VK_DEBUG_UTILS_MESSAGE_SEVERITY_WARNING_BIT_EXT |
              VK_DEBUG_UTILS_MESSAGE_SEVERITY_ERROR_BIT_EXT)
          .set_debug_messenger_type(
              VK_DEBUG_UTILS_MESSAGE_TYPE_GENERAL_BIT_EXT |
              VK_DEBUG_UTILS_MESSAGE_TYPE_VALIDATION_BIT_EXT |
              VK_DEBUG_UTILS_MESSAGE_TYPE_PERFORMANCE_BIT_EXT);
    } else if (desc.require_validation) {
      // Without the messenger no validation error can be counted, so "0 errors"
      // would be meaningless.
      return std::unexpected(
          std::string("validation required (--require-validation) but "
                      "VK_EXT_debug_utils is not "
                      "available, so validation errors cannot be counted"));
    } else {
      std::println(stderr,
                   "ckmpm: warning: VK_EXT_debug_utils not available; "
                   "validation errors not counted");
    }
  }
  // Debug labels name each timed pass in RenderDoc captures and validation
  // messages. With validation on, vk-bootstrap already enables the extension
  // for the messenger; otherwise enable it here when the loader offers it.
  const bool debug_labels = system->debug_utils_available;
  if (debug_labels && !use_validation) {
    instance_builder.enable_extension(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
  }
  const bool with_window = !desc.headless && desc.window != nullptr;
  if (with_window) {
    Uint32 count = 0;
    const char* const* extensions = SDL_Vulkan_GetInstanceExtensions(&count);
    if (extensions == nullptr) {
      return std::unexpected(std::format(
          "SDL_Vulkan_GetInstanceExtensions failed: {}", SDL_GetError()));
    }
    instance_builder.enable_extensions(count, extensions);
  }

  auto instance = instance_builder.build();
  if (!instance) {
    return std::unexpected(
        vkb_error("cannot create Vulkan 1.3 instance", instance.full_error()));
  }
  ctx->instance_ = instance->instance;
  ctx->messenger_ = instance->debug_messenger;
  ctx->validation_enabled_ = use_validation;
  ctx->debug_labels_ = debug_labels;
  volkLoadInstance(ctx->instance_);

  if (with_window && !SDL_Vulkan_CreateSurface(desc.window, ctx->instance_,
                                               nullptr, &ctx->surface_)) {
    return std::unexpected(
        std::format("SDL_Vulkan_CreateSurface failed: {}", SDL_GetError()));
  }

  VkPhysicalDeviceVulkan12Features features12{};
  features12.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES;
  features12.hostQueryReset = VK_TRUE;
  VkPhysicalDeviceVulkan13Features features13{};
  features13.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
  features13.synchronization2 = VK_TRUE;
  features13.dynamicRendering = VK_TRUE;

  vkb::PhysicalDeviceSelector selector(*instance);
  selector.set_minimum_version(1, 3)
      .set_required_features_12(features12)
      .set_required_features_13(features13);
  if (ctx->surface_ != VK_NULL_HANDLE) {
    selector.set_surface(ctx->surface_)
        .require_present(true)
        .add_required_extension(VK_KHR_SWAPCHAIN_EXTENSION_NAME);
  } else {
    selector.require_present(false);
  }
  auto candidates = selector.select_devices();
  if (!candidates) {
    return std::unexpected(vkb_error(
        "no Vulkan 1.3 device with synchronization2, dynamicRendering and "
        "hostQueryReset",
        candidates.full_error()));
  }

  // Keep devices that also have a graphics+compute queue with timestamps.
  struct Candidate {
    vkb::PhysicalDevice device;
    uint32_t family;
  };
  std::vector<Candidate> usable;
  for (auto& device : *candidates) {
    if (auto family =
            find_queue_family(device.physical_device, ctx->surface_)) {
      usable.push_back({.device = device, .family = *family});
    }
  }
  if (desc.adapter_substring) {
    const std::string needle = lowercase(*desc.adapter_substring);
    std::string names;
    for (const auto& c : usable) {
      names += (names.empty() ? "" : ", ") + c.device.name;
    }
    std::erase_if(usable, [&](const Candidate& c) {
      return !lowercase(c.device.name).contains(needle);
    });
    if (usable.empty()) {
      return std::unexpected(std::format(
          "no usable Vulkan device matches --adapter '{}' (available: {})",
          *desc.adapter_substring, names.empty() ? "none" : names));
    }
  }
  if (usable.empty()) {
    return std::unexpected(
        std::string("no Vulkan device has a graphics+compute queue with "
                    "timestamp support"));
  }
  auto chosen = std::ranges::min_element(usable, {}, [](const Candidate& c) {
    return device_type_rank(c.device.properties.deviceType);
  });

  bool has_float32_atomic_add = false;
  VkPhysicalDeviceShaderAtomicFloatFeaturesEXT atomic_float_enable{};
  atomic_float_enable.sType =
      VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT;
  if (chosen->device.is_extension_present(
          VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME)) {
    VkPhysicalDeviceShaderAtomicFloatFeaturesEXT atomic_float_supported{};
    atomic_float_supported.sType =
        VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SHADER_ATOMIC_FLOAT_FEATURES_EXT;
    VkPhysicalDeviceFeatures2 features2{};
    features2.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2;
    features2.pNext = &atomic_float_supported;
    vkGetPhysicalDeviceFeatures2(chosen->device.physical_device, &features2);
    if (atomic_float_supported.shaderBufferFloat32AtomicAdd == VK_TRUE &&
        chosen->device.enable_extension_if_present(
            VK_EXT_SHADER_ATOMIC_FLOAT_EXTENSION_NAME)) {
      atomic_float_enable.shaderBufferFloat32AtomicAdd = VK_TRUE;
      has_float32_atomic_add = true;
    }
  }

  vkb::DeviceBuilder device_builder(chosen->device);
  if (has_float32_atomic_add) {
    device_builder.add_pNext(&atomic_float_enable);
  }
  auto device = device_builder.build();
  if (!device) {
    return std::unexpected(
        vkb_error("cannot create Vulkan device", device.full_error()));
  }
  ctx->physical_device_ = chosen->device.physical_device;
  ctx->device_ = device->device;
  ctx->queue_family_ = chosen->family;
  ctx->float32_atomic_add_ = has_float32_atomic_add;
  volkLoadDevice(ctx->device_);
  vkGetDeviceQueue(ctx->device_, ctx->queue_family_, 0, &ctx->queue_);

  VkPhysicalDeviceSubgroupProperties subgroup{};
  subgroup.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_SUBGROUP_PROPERTIES;
  VkPhysicalDeviceDriverProperties driver{};
  driver.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES;
  driver.pNext = &subgroup;
  VkPhysicalDeviceProperties2 props{};
  props.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2;
  props.pNext = &driver;
  vkGetPhysicalDeviceProperties2(ctx->physical_device_, &props);
  constexpr VkSubgroupFeatureFlags kMergeOps =
      VK_SUBGROUP_FEATURE_BASIC_BIT | VK_SUBGROUP_FEATURE_BALLOT_BIT |
      VK_SUBGROUP_FEATURE_ARITHMETIC_BIT |
      VK_SUBGROUP_FEATURE_SHUFFLE_RELATIVE_BIT;
  ctx->subgroup_merge_ =
      (subgroup.supportedStages & VK_SHADER_STAGE_COMPUTE_BIT) != 0U &&
      (subgroup.supportedOperations & kMergeOps) == kMergeOps;
  ctx->device_name_ = props.properties.deviceName;
  // NVIDIA: a grid suballocated in VMA's first (32 MiB) block made p2g/g2p
  // ~2x slower on an RTX 3050; on Intel (Iris Xe) a dedicated grid was 2-6 %
  // slower at 32^3 instead. docs/methods/gpu-memory.md.
  constexpr uint32_t kVendorNvidia = 0x10DE;
  ctx->dedicated_grid_ = props.properties.vendorID == kVendorNvidia;
  ctx->driver_info_ = std::format(
      "{} {} (Vulkan {}.{}.{})", driver.driverName, driver.driverInfo,
      VK_API_VERSION_MAJOR(props.properties.apiVersion),
      VK_API_VERSION_MINOR(props.properties.apiVersion),
      VK_API_VERSION_PATCH(props.properties.apiVersion));
  ctx->timestamp_period_ns_ =
      static_cast<double>(props.properties.limits.timestampPeriod);
  ctx->max_compute_groups_ = {
      props.properties.limits.maxComputeWorkGroupCount[0],
      props.properties.limits.maxComputeWorkGroupCount[1],
      props.properties.limits.maxComputeWorkGroupCount[2]};

  uint32_t family_count = 0;
  vkGetPhysicalDeviceQueueFamilyProperties(ctx->physical_device_, &family_count,
                                           nullptr);
  std::vector<VkQueueFamilyProperties> families(family_count);
  vkGetPhysicalDeviceQueueFamilyProperties(ctx->physical_device_, &family_count,
                                           families.data());
  ctx->timestamp_valid_bits_ = families[ctx->queue_family_].timestampValidBits;

  VmaAllocatorCreateInfo allocator_info{};
  allocator_info.vulkanApiVersion = VK_API_VERSION_1_3;
  allocator_info.instance = ctx->instance_;
  allocator_info.physicalDevice = ctx->physical_device_;
  allocator_info.device = ctx->device_;
  VmaVulkanFunctions functions{};
  if (const VkResult r =
          vmaImportVulkanFunctionsFromVolk(&allocator_info, &functions);
      r != VK_SUCCESS) {
    return std::unexpected(std::format(
        "vmaImportVulkanFunctionsFromVolk failed ({})", vk_result_name(r)));
  }
  allocator_info.pVulkanFunctions = &functions;
  if (const VkResult r = vmaCreateAllocator(&allocator_info, &ctx->allocator_);
      r != VK_SUCCESS) {
    return std::unexpected(
        std::format("vmaCreateAllocator failed ({})", vk_result_name(r)));
  }

  return ctx;
}

GpuContext::~GpuContext() {
  if (device_ != VK_NULL_HANDLE) {
    vkDeviceWaitIdle(device_);
    if (allocator_ != VK_NULL_HANDLE) {
      vmaDestroyAllocator(allocator_);
    }
    vkDestroyDevice(device_, nullptr);
  }
  if (instance_ != VK_NULL_HANDLE) {
    if (surface_ != VK_NULL_HANDLE) {
      vkDestroySurfaceKHR(instance_, surface_, nullptr);
    }
    if (messenger_ != VK_NULL_HANDLE) {
      vkDestroyDebugUtilsMessengerEXT(instance_, messenger_, nullptr);
    }
    vkDestroyInstance(instance_, nullptr);
  }
}

}  // namespace ckmpm
