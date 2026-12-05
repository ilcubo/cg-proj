#pragma once

#include "gpu/compute.hpp"

#include <volk.h>

#include <glm/mat4x4.hpp>

#include <cstdint>

namespace ckmpm {

class Buffer;
class GpuContext;

// Draws particles as small flat-coloured squares (6 vertices each) from a
// buffer of vec4 positions, inside the caller's dynamic-rendering pass. No
// vertex buffers, no depth.
class PointRenderer {
 public:
  // `positions` is bound once and must outlive the renderer.
  PointRenderer(GpuContext& context, VkFormat color_format,
                const Buffer& positions);
  ~PointRenderer();
  PointRenderer(const PointRenderer&) = delete;
  PointRenderer& operator=(const PointRenderer&) = delete;

  // Sets viewport and scissor to `extent` and draws `count` particles.
  void record(VkCommandBuffer cmd, uint32_t count, const glm::mat4& view_proj,
              VkExtent2D extent) const;

 private:
  // Builds pipeline_ over layout_; throws (leaking nothing) on failure.
  void create_pipeline(VkFormat color_format);

  VkDevice device_ = VK_NULL_HANDLE;
  DescriptorSet set_;
  VkPipelineLayout layout_ = VK_NULL_HANDLE;
  VkPipeline pipeline_ = VK_NULL_HANDLE;
};

}  // namespace ckmpm
