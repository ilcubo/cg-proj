#pragma once

#include "gpu/compute.hpp"

#include <volk.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstdint>

namespace ckmpm {

class Buffer;

// Background of the particle pass (raw values: the target is UNORM and the
// shaders encode to sRGB themselves; docs/methods/rendering.md).
inline constexpr VkClearColorValue kClearColor = {{0.08F, 0.09F, 0.11F, 1.0F}};

// Default particle square size on screen, in pixels.
inline constexpr float kDefaultPointPixels = 3.0F;

class GpuContext;

// Draws particles as small flat-coloured squares (6 vertices each) from a
// buffer of vec4 positions, plus an optional 12-edge wireframe domain box,
// inside the caller's dynamic-rendering pass. No vertex buffers, no depth.
class PointRenderer {
 public:
  // `positions` is bound once and must outlive the renderer.
  PointRenderer(GpuContext& context, VkFormat color_format,
                const Buffer& positions);
  ~PointRenderer();
  PointRenderer(const PointRenderer&) = delete;
  PointRenderer& operator=(const PointRenderer&) = delete;

  // Sets viewport and scissor to `extent` and draws the 12-edge wireframe box
  // `[box_lo, box_hi]` followed by `count` particles, each a square
  // `point_pixels` wide.
  void record(VkCommandBuffer cmd, uint32_t count, const glm::mat4& view_proj,
              VkExtent2D extent, glm::vec3 box_lo, glm::vec3 box_hi,
              float point_pixels = kDefaultPointPixels) const;

 private:
  // Builds pipeline_ and box_pipeline_; throws (leaking nothing) on failure.
  void create_pipelines(VkFormat color_format);

  VkDevice device_ = VK_NULL_HANDLE;
  DescriptorSet set_;
  VkPipelineLayout layout_ = VK_NULL_HANDLE;
  VkPipeline pipeline_ = VK_NULL_HANDLE;
  VkPipelineLayout box_layout_ = VK_NULL_HANDLE;
  VkPipeline box_pipeline_ = VK_NULL_HANDLE;
};

}  // namespace ckmpm
