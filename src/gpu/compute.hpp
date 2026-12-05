#pragma once

#include <volk.h>

#include <cstdint>
#include <span>
#include <string_view>

#include "shared/sim_shared.h"

namespace ckmpm {

class Buffer;
class GpuContext;

// Workgroups needed for `items` invocations of `local` threads each.
constexpr uint32_t groups_for(uint32_t items,
                              uint32_t local = gpu::kWorkgroupSize) {
  return (items / local) + (items % local != 0 ? 1U : 0U);
}

// Throws std::invalid_argument (naming `what`, the item count and the limit)
// if `items` invocations need more than `max_groups` workgroups of
// gpu::kWorkgroupSize, i.e. more than one 1D dispatch can launch
// (maxComputeWorkGroupCount[0]).
void check_dispatch(uint32_t items, uint32_t max_groups, std::string_view what);

struct BindingDesc {
  uint32_t binding;
  VkDescriptorType type;  // STORAGE_BUFFER or UNIFORM_BUFFER
  const Buffer* buffer;   // whole buffer; must outlive the DescriptorSet
};

// One descriptor set layout and its set (one buffer per binding). Several
// pipelines can share it.
class DescriptorSet {
 public:
  // Throws std::invalid_argument for a null buffer or a type other than
  // STORAGE_BUFFER / UNIFORM_BUFFER.
  // `stages`: shader stages that see the bindings (compute by default).
  DescriptorSet(GpuContext& context, std::span<const BindingDesc> bindings,
                VkShaderStageFlags stages = VK_SHADER_STAGE_COMPUTE_BIT);
  ~DescriptorSet();
  DescriptorSet(const DescriptorSet&) = delete;
  DescriptorSet& operator=(const DescriptorSet&) = delete;

  [[nodiscard]] VkDescriptorSetLayout layout() const { return layout_; }
  [[nodiscard]] VkDescriptorSet set() const { return set_; }

 private:
  VkDevice device_ = VK_NULL_HANDLE;
  VkDescriptorSetLayout layout_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  VkDescriptorSet set_ = VK_NULL_HANDLE;
};

// A compute pipeline over one descriptor set layout and one compute-stage push
// constant range of push_size bytes at offset 0 (none if 0). `local_size_x`
// of the shader must be gpu::kWorkgroupSize if groups_for is used.
class ComputePipeline {
 public:
  // `spec_constants[i]` sets the uint specialization constant with
  // constant_id i (none by default).
  ComputePipeline(GpuContext& context, std::span<const uint32_t> spirv,
                  VkDescriptorSetLayout set_layout, uint32_t push_size,
                  std::span<const uint32_t> spec_constants = {});
  ~ComputePipeline();
  ComputePipeline(const ComputePipeline&) = delete;
  ComputePipeline& operator=(const ComputePipeline&) = delete;

  // Binds the pipeline and `set`, pushes push_size bytes from `push` and
  // dispatches. `push` may be null only if push_size is 0.
  void dispatch(VkCommandBuffer cmd, VkDescriptorSet set, const void* push,
                uint32_t groups_x, uint32_t groups_y = 1,
                uint32_t groups_z = 1) const;

 private:
  VkDevice device_ = VK_NULL_HANDLE;
  VkPipelineLayout layout_ = VK_NULL_HANDLE;
  VkPipeline pipeline_ = VK_NULL_HANDLE;
  uint32_t push_size_ = 0;
};

}  // namespace ckmpm
