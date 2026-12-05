#pragma once

#include <volk.h>

#include <cstddef>
#include <functional>
#include <span>

namespace ckmpm {

class Buffer;
class GpuContext;

// Synchronous one-off submissions (setup, upload, readback): owns a command
// pool and a fence on the context's queue. Not for the per-frame path.
class OneShot {
 public:
  explicit OneShot(GpuContext& context);
  ~OneShot();
  OneShot(const OneShot&) = delete;
  OneShot& operator=(const OneShot&) = delete;

  // Records `record` into a fresh command buffer, submits it and waits.
  void run(const std::function<void(VkCommandBuffer)>& record);
  // Copies `data` to the start of `dst` through a staging buffer; later compute
  // and vertex shader work sees the data. Throws std::invalid_argument if it
  // does not fit.
  void upload(Buffer& dst, std::span<const std::byte> data);
  // Copies the first out.size() bytes of `src` into `out` through a staging
  // buffer; earlier compute writes are visible. Throws std::invalid_argument
  // if `src` is smaller.
  void download(const Buffer& src, std::span<std::byte> out);

 private:
  GpuContext& context_;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  VkCommandBuffer cmd_ = VK_NULL_HANDLE;
  VkFence fence_ = VK_NULL_HANDLE;
};

}  // namespace ckmpm
