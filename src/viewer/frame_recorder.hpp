#pragma once

#include "gpu/buffer.hpp"
#include "viewer/point_renderer.hpp"

#include <volk.h>

#include <vk_mem_alloc.h>

#include <cstdint>
#include <filesystem>
#include <vector>

namespace ckmpm {

class GpuContext;
class GpuSimulator;

// Headless frame capture for `--run --record`: draws the simulator's particles
// and the wall box like the viewer (default camera, no ImGui) into an offscreen
// R8G8B8A8_UNORM image, copies it back and writes a binary PPM (P6). Each
// capture submits and waits on its own command buffer, so it runs between
// simulation batches and never inside a timed one.
class FrameRecorder {
 public:
  FrameRecorder(GpuContext& context, const GpuSimulator& sim, uint32_t width,
                uint32_t height);
  ~FrameRecorder();
  FrameRecorder(const FrameRecorder&) = delete;
  FrameRecorder& operator=(const FrameRecorder&) = delete;

  // Renders the simulator's current positions; returns width * height RGBA8
  // pixels, rows top to bottom. The simulator's previous submissions must
  // have completed (fence waited).
  [[nodiscard]] std::vector<uint8_t> render();
  // render(), then write_ppm to `path`.
  void capture(const std::filesystem::path& path);

  [[nodiscard]] VkExtent2D extent() const { return extent_; }

 private:
  void destroy_handles() noexcept;

  GpuContext& ctx_;
  const GpuSimulator& sim_;
  VkExtent2D extent_;
  VkImage image_ = VK_NULL_HANDLE;
  VmaAllocation image_alloc_ = VK_NULL_HANDLE;
  VkImageView view_ = VK_NULL_HANDLE;
  Buffer readback_;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  VkCommandBuffer cmd_ = VK_NULL_HANDLE;
  VkFence fence_ = VK_NULL_HANDLE;
  PointRenderer points_;
};

// Writes `width * height` RGBA8 pixels (rows top to bottom, tightly packed)
// as a binary PPM, dropping alpha. Throws std::runtime_error on I/O failure.
void write_ppm(const std::filesystem::path& path, const uint8_t* rgba,
               uint32_t width, uint32_t height);

}  // namespace ckmpm
