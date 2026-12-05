#include "gpu/compute.hpp"

#include "gpu/buffer.hpp"
#include "gpu/context.hpp"
#include "gpu/vk_check.hpp"

#include <format>
#include <map>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace ckmpm {

void check_dispatch(uint32_t items, uint32_t max_groups,
                    std::string_view what) {
  if (groups_for(items) > max_groups) {
    throw std::invalid_argument(std::format(
        "{}: {} items need {} workgroups of {}, the device allows {} per "
        "dispatch",
        what, items, groups_for(items), gpu::kWorkgroupSize, max_groups));
  }
}

DescriptorSet::DescriptorSet(GpuContext& context,
                             std::span<const BindingDesc> bindings,
                             VkShaderStageFlags stages)
    : device_(context.device()) {
  std::vector<VkDescriptorSetLayoutBinding> layout_bindings;
  std::map<VkDescriptorType, uint32_t> counts;
  for (const BindingDesc& b : bindings) {
    if (b.buffer == nullptr) {
      throw std::invalid_argument("DescriptorSet: null buffer");
    }
    if (b.type != VK_DESCRIPTOR_TYPE_STORAGE_BUFFER &&
        b.type != VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER) {
      throw std::invalid_argument("DescriptorSet: unsupported descriptor type");
    }
    VkDescriptorSetLayoutBinding lb{};
    lb.binding = b.binding;
    lb.descriptorType = b.type;
    lb.descriptorCount = 1;
    lb.stageFlags = stages;
    layout_bindings.push_back(lb);
    ++counts[b.type];
  }
  std::vector<VkDescriptorPoolSize> pool_sizes;
  pool_sizes.reserve(counts.size());
  for (const auto& [type, count] : counts) {
    pool_sizes.push_back({.type = type, .descriptorCount = count});
  }

  try {
    VkDescriptorSetLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
    layout_info.bindingCount = static_cast<uint32_t>(layout_bindings.size());
    layout_info.pBindings = layout_bindings.data();
    vk_check(
        vkCreateDescriptorSetLayout(device_, &layout_info, nullptr, &layout_),
        "vkCreateDescriptorSetLayout");

    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.maxSets = 1;
    pool_info.poolSizeCount = static_cast<uint32_t>(pool_sizes.size());
    pool_info.pPoolSizes = pool_sizes.data();
    vk_check(vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool_),
             "vkCreateDescriptorPool");

    VkDescriptorSetAllocateInfo set_info{};
    set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
    set_info.descriptorPool = pool_;
    set_info.descriptorSetCount = 1;
    set_info.pSetLayouts = &layout_;
    vk_check(vkAllocateDescriptorSets(device_, &set_info, &set_),
             "vkAllocateDescriptorSets");
  } catch (...) {
    vkDestroyDescriptorPool(device_, pool_, nullptr);
    vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
    throw;
  }

  std::vector<VkDescriptorBufferInfo> infos;
  infos.reserve(bindings.size());  // pointers into it must stay valid
  std::vector<VkWriteDescriptorSet> writes;
  writes.reserve(bindings.size());
  for (const BindingDesc& b : bindings) {
    infos.push_back(
        {.buffer = b.buffer->handle(), .offset = 0, .range = VK_WHOLE_SIZE});
    VkWriteDescriptorSet write{};
    write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
    write.dstSet = set_;
    write.dstBinding = b.binding;
    write.descriptorCount = 1;
    write.descriptorType = b.type;
    write.pBufferInfo = &infos.back();
    writes.push_back(write);
  }
  vkUpdateDescriptorSets(device_, static_cast<uint32_t>(writes.size()),
                         writes.data(), 0, nullptr);
}

DescriptorSet::~DescriptorSet() {
  vkDestroyDescriptorPool(device_, pool_, nullptr);  // frees set_
  vkDestroyDescriptorSetLayout(device_, layout_, nullptr);
}

ComputePipeline::ComputePipeline(GpuContext& context,
                                 std::span<const uint32_t> spirv,
                                 VkDescriptorSetLayout set_layout,
                                 uint32_t push_size,
                                 std::span<const uint32_t> spec_constants)
    : device_(context.device()), push_size_(push_size) {
  VkShaderModule shader = VK_NULL_HANDLE;
  try {
    VkShaderModuleCreateInfo shader_info{};
    shader_info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    shader_info.codeSize = spirv.size_bytes();
    shader_info.pCode = spirv.data();
    vk_check(vkCreateShaderModule(device_, &shader_info, nullptr, &shader),
             "vkCreateShaderModule");

    const VkPushConstantRange push_range{
        .stageFlags = VK_SHADER_STAGE_COMPUTE_BIT,
        .offset = 0,
        .size = push_size};
    VkPipelineLayoutCreateInfo layout_info{};
    layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    layout_info.setLayoutCount = 1;
    layout_info.pSetLayouts = &set_layout;
    layout_info.pushConstantRangeCount = push_size > 0 ? 1U : 0U;
    layout_info.pPushConstantRanges = &push_range;
    vk_check(vkCreatePipelineLayout(device_, &layout_info, nullptr, &layout_),
             "vkCreatePipelineLayout");

    VkComputePipelineCreateInfo pipeline_info{};
    pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
    pipeline_info.stage.sType =
        VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    pipeline_info.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    pipeline_info.stage.module = shader;
    pipeline_info.stage.pName = "main";
    std::vector<VkSpecializationMapEntry> entries;
    entries.reserve(spec_constants.size());
    for (uint32_t i = 0; i < spec_constants.size(); ++i) {
      entries.push_back({.constantID = i,
                         .offset = i * static_cast<uint32_t>(sizeof(uint32_t)),
                         .size = sizeof(uint32_t)});
    }
    const VkSpecializationInfo spec_info{
        .mapEntryCount = static_cast<uint32_t>(entries.size()),
        .pMapEntries = entries.data(),
        .dataSize = spec_constants.size_bytes(),
        .pData = spec_constants.data()};
    if (!spec_constants.empty()) {
      pipeline_info.stage.pSpecializationInfo = &spec_info;
    }
    pipeline_info.layout = layout_;
    vk_check(vkCreateComputePipelines(device_, VK_NULL_HANDLE, 1,
                                      &pipeline_info, nullptr, &pipeline_),
             "vkCreateComputePipelines");
  } catch (...) {
    vkDestroyPipelineLayout(device_, layout_, nullptr);
    vkDestroyShaderModule(device_, shader, nullptr);
    throw;
  }
  vkDestroyShaderModule(device_, shader, nullptr);
}

ComputePipeline::~ComputePipeline() {
  vkDestroyPipeline(device_, pipeline_, nullptr);
  vkDestroyPipelineLayout(device_, layout_, nullptr);
}

void ComputePipeline::dispatch(VkCommandBuffer cmd, VkDescriptorSet set,
                               const void* push, uint32_t groups_x,
                               uint32_t groups_y, uint32_t groups_z) const {
  if (push_size_ > 0 && push == nullptr) {
    throw std::invalid_argument("ComputePipeline::dispatch: null push data");
  }
  vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_);
  vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_COMPUTE, layout_, 0, 1,
                          &set, 0, nullptr);
  if (push_size_ > 0) {
    vkCmdPushConstants(cmd, layout_, VK_SHADER_STAGE_COMPUTE_BIT, 0, push_size_,
                       push);
  }
  vkCmdDispatch(cmd, groups_x, groups_y, groups_z);
}

}  // namespace ckmpm
