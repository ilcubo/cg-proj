#include "viewer/frame_recorder.hpp"

#include "gpu/barrier.hpp"
#include "gpu/context.hpp"
#include "gpu/vk_check.hpp"
#include "sim/gpu_simulator.hpp"
#include "viewer/camera.hpp"

#include <glm/vec3.hpp>

#include <cstddef>
#include <cstdint>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace ckmpm {

namespace {

constexpr VkFormat kFormat = VK_FORMAT_R8G8B8A8_UNORM;

void image_barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout old_layout,
                   VkImageLayout new_layout, VkPipelineStageFlags2 src_stage,
                   VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                   VkAccessFlags2 dst_access) {
  VkImageMemoryBarrier2 barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
  barrier.srcStageMask = src_stage;
  barrier.srcAccessMask = src_access;
  barrier.dstStageMask = dst_stage;
  barrier.dstAccessMask = dst_access;
  barrier.oldLayout = old_layout;
  barrier.newLayout = new_layout;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image;
  barrier.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                              .baseMipLevel = 0,
                              .levelCount = 1,
                              .baseArrayLayer = 0,
                              .layerCount = 1};
  VkDependencyInfo dep{};
  dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
  dep.imageMemoryBarrierCount = 1;
  dep.pImageMemoryBarriers = &barrier;
  vkCmdPipelineBarrier2(cmd, &dep);
}

}  // namespace

void write_ppm(const std::filesystem::path& path, const uint8_t* rgba,
               uint32_t width, uint32_t height) {
  const std::size_t pixels = std::size_t{width} * height;
  std::vector<char> rgb(pixels * 3);
  for (std::size_t i = 0; i < pixels; ++i) {
    rgb[(3 * i) + 0] = static_cast<char>(rgba[(4 * i) + 0]);
    rgb[(3 * i) + 1] = static_cast<char>(rgba[(4 * i) + 1]);
    rgb[(3 * i) + 2] = static_cast<char>(rgba[(4 * i) + 2]);
  }
  std::ofstream out(path, std::ios::binary);
  const std::string header = std::format("P6\n{} {}\n255\n", width, height);
  out.write(header.data(), static_cast<std::streamsize>(header.size()));
  out.write(rgb.data(), static_cast<std::streamsize>(rgb.size()));
  if (!out) {
    throw std::runtime_error("cannot write frame " + path.string());
  }
}

FrameRecorder::FrameRecorder(GpuContext& context, const GpuSimulator& sim,
                             uint32_t width, uint32_t height)
    : ctx_(context),
      sim_(sim),
      extent_{.width = width, .height = height},
      readback_(Buffer::host_visible(context, VkDeviceSize{width} * height * 4,
                                     VK_BUFFER_USAGE_TRANSFER_DST_BIT)),
      points_(context, kFormat, sim.positions()) {
  const VkDevice device = ctx_.device();
  try {
    VkImageCreateInfo image_info{};
    image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    image_info.imageType = VK_IMAGE_TYPE_2D;
    image_info.format = kFormat;
    image_info.extent = {.width = width, .height = height, .depth = 1};
    image_info.mipLevels = 1;
    image_info.arrayLayers = 1;
    image_info.samples = VK_SAMPLE_COUNT_1_BIT;
    image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
    image_info.usage =
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VmaAllocationCreateInfo alloc_info{};
    alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
    vk_check(vmaCreateImage(ctx_.allocator(), &image_info, &alloc_info, &image_,
                            &image_alloc_, nullptr),
             "vmaCreateImage");

    VkImageViewCreateInfo view_info{};
    view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    view_info.image = image_;
    view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
    view_info.format = kFormat;
    view_info.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                                  .baseMipLevel = 0,
                                  .levelCount = 1,
                                  .baseArrayLayer = 0,
                                  .layerCount = 1};
    vk_check(vkCreateImageView(device, &view_info, nullptr, &view_),
             "vkCreateImageView");

    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pool_info.queueFamilyIndex = ctx_.queue_family();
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
    destroy_handles();
    throw;
  }
}

FrameRecorder::~FrameRecorder() { destroy_handles(); }

void FrameRecorder::destroy_handles() noexcept {
  const VkDevice device = ctx_.device();
  if (fence_ != VK_NULL_HANDLE) {
    vkDestroyFence(device, fence_, nullptr);
    fence_ = VK_NULL_HANDLE;
  }
  if (pool_ != VK_NULL_HANDLE) {
    vkDestroyCommandPool(device, pool_, nullptr);
    pool_ = VK_NULL_HANDLE;
  }
  if (view_ != VK_NULL_HANDLE) {
    vkDestroyImageView(device, view_, nullptr);
    view_ = VK_NULL_HANDLE;
  }
  if (image_ != VK_NULL_HANDLE) {
    vmaDestroyImage(ctx_.allocator(), image_, image_alloc_);
    image_ = VK_NULL_HANDLE;
  }
}

std::vector<uint8_t> FrameRecorder::render() {
  const VkDevice device = ctx_.device();
  vk_check(vkResetCommandBuffer(cmd_, 0), "vkResetCommandBuffer");
  VkCommandBufferBeginInfo begin{};
  begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  begin.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  vk_check(vkBeginCommandBuffer(cmd_, &begin), "vkBeginCommandBuffer");

  // The simulation's last g2p (an earlier submission) wrote the positions.
  compute_to_vertex(cmd_);
  image_barrier(cmd_, image_, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

  VkRenderingAttachmentInfo color{};
  color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
  color.imageView = view_;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  color.clearValue.color = kClearColor;
  VkRenderingInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
  info.renderArea = {.offset = {.x = 0, .y = 0}, .extent = extent_};
  info.layerCount = 1;
  info.colorAttachmentCount = 1;
  info.pColorAttachments = &color;
  vkCmdBeginRendering(cmd_, &info);
  const OrbitCamera camera;
  const Derived& d = sim_.derived();
  points_.record(cmd_, sim_.num_particles(),
                 camera.view_proj(sim_.params().domain, extent_), extent_,
                 glm::vec3(static_cast<float>(d.wall_lo)),
                 glm::vec3(static_cast<float>(d.wall_hi)));
  vkCmdEndRendering(cmd_);

  image_barrier(cmd_, image_, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_READ_BIT);
  VkBufferImageCopy region{};
  region.imageSubresource = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                             .mipLevel = 0,
                             .baseArrayLayer = 0,
                             .layerCount = 1};
  region.imageExtent = {
      .width = extent_.width, .height = extent_.height, .depth = 1};
  vkCmdCopyImageToBuffer(cmd_, image_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                         readback_.handle(), 1, &region);
  memory_barrier(cmd_, VK_PIPELINE_STAGE_2_COPY_BIT,
                 VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_2_HOST_BIT,
                 VK_ACCESS_2_HOST_READ_BIT);
  // The next batch's first pass may overwrite the positions the vertex
  // shader read: execution dependency only (same as the viewer).
  memory_barrier(cmd_, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_NONE,
                 VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE);
  vk_check(vkEndCommandBuffer(cmd_), "vkEndCommandBuffer");

  VkCommandBufferSubmitInfo cmd_info{};
  cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
  cmd_info.commandBuffer = cmd_;
  VkSubmitInfo2 submit{};
  submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
  submit.commandBufferInfoCount = 1;
  submit.pCommandBufferInfos = &cmd_info;
  vk_check(vkResetFences(device, 1, &fence_), "vkResetFences");
  vk_check(vkQueueSubmit2(ctx_.queue(), 1, &submit, fence_), "vkQueueSubmit2");
  vk_check(vkWaitForFences(device, 1, &fence_, VK_TRUE, UINT64_MAX),
           "vkWaitForFences");
  readback_.invalidate();
  const auto* bytes = static_cast<const uint8_t*>(readback_.mapped());
  return {bytes, bytes + readback_.size()};
}

void FrameRecorder::capture(const std::filesystem::path& path) {
  const std::vector<uint8_t> rgba = render();
  write_ppm(path, rgba.data(), extent_.width, extent_.height);
}

}  // namespace ckmpm
