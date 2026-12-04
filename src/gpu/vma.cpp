// The single translation unit that compiles the Vulkan Memory Allocator.
// Functions come from volk (vmaImportVulkanFunctionsFromVolk), never from the loader.
#include <volk.h>

#define VMA_STATIC_VULKAN_FUNCTIONS 0
#define VMA_DYNAMIC_VULKAN_FUNCTIONS 0
#define VMA_IMPLEMENTATION
#include <vk_mem_alloc.h>
