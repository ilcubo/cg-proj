#pragma once

#include "gpu/compute.hpp"
#include "sim/sim_params.hpp"

#include <volk.h>

#include <glm/mat4x4.hpp>
#include <glm/vec3.hpp>

#include <cstdint>

namespace ckmpm {

class Buffer;
class GpuContext;

// Background of the particle pass (raw values: the target is UNORM and the
// shaders encode to sRGB themselves; docs/methods/rendering.md).
inline constexpr VkClearColorValue kClearColor = {{0.08F, 0.09F, 0.11F, 1.0F}};

// Default particle square size on screen (used by headless --record).
inline constexpr float kDefaultPointPixels = 3.0F;
// Larger default size for shaded sphere impostors in the interactive viewer.
inline constexpr float kViewerDefaultPointPixels = 4.5F;

// Visual style for particles and the domain box. Defaults preserve the classic
// flat height-ramp squares and 12-edge box used by headless --record.
struct PointStyle {
  glm::vec3 color_lo{0.05F, 0.25F, 0.80F};
  glm::vec3 color_hi{0.95F, 0.45F, 0.10F};
  bool shaded_spheres = false;
  bool floor_grid = false;

  // Method-tinted shaded spheres + grounded floor grid for the viewer:
  // cool blue for Q, warm amber/orange for CK so particle colours reinforce
  // the Q/CK colour convention instead of mixing them.
  [[nodiscard]] static constexpr PointStyle for_kernel(Kernel kernel) {
    if (kernel == Kernel::Compact) {
      return PointStyle{.color_lo = {0.58F, 0.24F, 0.05F},
                        .color_hi = {0.98F, 0.62F, 0.24F},
                        .shaded_spheres = true,
                        .floor_grid = true};
    }
    return PointStyle{.color_lo = {0.11F, 0.28F, 0.62F},
                      .color_hi = {0.46F, 0.74F, 0.98F},
                      .shaded_spheres = true,
                      .floor_grid = true};
  }
};

// Draws particles (flat squares or shaded sphere impostors) from a buffer of
// vec4 positions, plus a 12-edge wireframe domain box (and optional 8x8 floor
// grid), inside the caller's dynamic-rendering pass. No vertex buffers, no
// depth.
class PointRenderer {
 public:
  // `positions` is bound once and must outlive the renderer.
  PointRenderer(GpuContext& context, VkFormat color_format,
                const Buffer& positions);
  ~PointRenderer();
  PointRenderer(const PointRenderer&) = delete;
  PointRenderer& operator=(const PointRenderer&) = delete;

  // Sets viewport and scissor to `extent` and draws the wireframe box
  // `[box_lo, box_hi]` followed by `count` particles.
  void record(VkCommandBuffer cmd, uint32_t count, const glm::mat4& view_proj,
              VkExtent2D extent, glm::vec3 box_lo, glm::vec3 box_hi,
              float point_pixels = kDefaultPointPixels,
              const PointStyle& style = {}) const;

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
