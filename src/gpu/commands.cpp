#include "gpu/commands.hpp"

#include "gpu/barrier.hpp"
#include "gpu/buffer.hpp"
#include "gpu/context.hpp"
#include "gpu/vk_check.hpp"

#include <cstring>
#include <stdexcept>

namespace ckmpm {

OneShot::OneShot(GpuContext& context) : context_(context) {
  const VkDevice device = context_.device();
  try {
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
    pool_info.queueFamilyIndex = context_.queue_family();
    vk_check(vkCreateCommandPool(device, &pool_info, nullptr, &pool_),
             "vkCreateCommandPool");

    VkCommandBufferAllocateInfo cmd_info{};
    cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cmd_info.commandPool = pool_;
    cmd_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cmd_info.commandBufferCount = 1;
    vk_check(vkAllocateCommandBuffers(device, &cmd_info, &cmd_),
             "vkAllocateCommandBuffers");

    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    vk_check(vkCreateFence(device, &fence_info, nullptr, &fence_),
             "vkCreateFence");
  } catch (...) {
    vkDestroyFence(device, fence_, nullptr);
    vkDestroyCommandPool(device, pool_, nullptr);
    throw;
  }
}

OneShot::~OneShot() {
  const VkDevice device = context_.device();
  vkDestroyFence(device, fence_, nullptr);
  vkDestroyCommandPool(device, pool_, nullptr);  // frees cmd_
}

void OneShot::run(const std::function<void(VkCommandBuffer)>& record) {
  const VkDevice device = context_.device();
  vk_check(vkResetCommandPool(device, pool_, 0), "vkResetCommandPool");

  VkCommandBufferBeginInfo begin_info{};
  begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vk_check(vkBeginCommandBuffer(cmd_, &begin_info), "vkBeginCommandBuffer");
  record(cmd_);
  vk_check(vkEndCommandBuffer(cmd_), "vkEndCommandBuffer");

  VkCommandBufferSubmitInfo cmd_submit{};
  cmd_submit.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
  cmd_submit.commandBuffer = cmd_;
  VkSubmitInfo2 submit{};
  submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
  submit.commandBufferInfoCount = 1;
  submit.pCommandBufferInfos = &cmd_submit;
  vk_check(vkResetFences(device, 1, &fence_), "vkResetFences");
  vk_check(vkQueueSubmit2(context_.queue(), 1, &submit, fence_),
           "vkQueueSubmit2");
  vk_check(vkWaitForFences(device, 1, &fence_, VK_TRUE, UINT64_MAX),
           "vkWaitForFences");
}

void OneShot::upload(Buffer& dst, std::span<const std::byte> data) {
  if (data.size() > dst.size()) {
    throw std::invalid_argument("OneShot::upload: data larger than buffer");
  }
  if (data.empty()) {
    return;
  }
  const Buffer staging = Buffer::host_visible(context_, data.size(),
                                              VK_BUFFER_USAGE_TRANSFER_SRC_BIT);
  std::memcpy(staging.mapped(), data.data(), data.size());
  staging.flush();
  run([&](VkCommandBuffer cmd) {
    const VkBufferCopy region{
        .srcOffset = 0, .dstOffset = 0, .size = data.size()};
    vkCmdCopyBuffer(cmd, staging.handle(), dst.handle(), 1, &region);
    transfer_to_shaders(cmd);
  });
}

void OneShot::download(const Buffer& src, std::span<std::byte> out) {
  if (out.size() > src.size()) {
    throw std::invalid_argument(
        "OneShot::download: buffer smaller than output");
  }
  if (out.empty()) {
    return;
  }
  const Buffer staging = Buffer::host_visible(context_, out.size(),
                                              VK_BUFFER_USAGE_TRANSFER_DST_BIT);
  run([&](VkCommandBuffer cmd) {
    compute_to_transfer(cmd);
    const VkBufferCopy region{
        .srcOffset = 0, .dstOffset = 0, .size = out.size()};
    vkCmdCopyBuffer(cmd, src.handle(), staging.handle(), 1, &region);
    transfer_to_host(cmd);
  });
  staging.invalidate();
  std::memcpy(out.data(), staging.mapped(), out.size());
}

}  // namespace ckmpm
