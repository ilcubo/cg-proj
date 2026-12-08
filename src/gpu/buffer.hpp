#pragma once

#include <volk.h>

#include <vk_mem_alloc.h>

namespace ckmpm {

class GpuContext;

// Move-only VMA buffer. The GpuContext (its allocator) must outlive it.
class Buffer {
 public:
  // GPU-only memory; TRANSFER_SRC and TRANSFER_DST are added to `usage`.
  // `dedicated` gives the buffer its own VkDeviceMemory instead of a
  // suballocation in a shared VMA block.
  static Buffer device_local(GpuContext& context, VkDeviceSize size,
                             VkBufferUsageFlags usage, bool dedicated = false);
  // Persistently mapped, host random access (staging and readback); `usage` is
  // used as given.
  static Buffer host_visible(GpuContext& context, VkDeviceSize size,
                             VkBufferUsageFlags usage);

  ~Buffer();
  Buffer(const Buffer&) = delete;
  Buffer& operator=(const Buffer&) = delete;
  Buffer(Buffer&& other) noexcept;
  Buffer& operator=(Buffer&& other) noexcept;

  [[nodiscard]] VkBuffer handle() const { return buffer_; }
  [[nodiscard]] VkDeviceSize size() const { return size_; }
  // nullptr for device-local buffers.
  [[nodiscard]] void* mapped() const { return mapped_; }

  // Make host writes visible to the device / device writes visible to the host
  // (no-ops on coherent memory). Whole buffer.
  void flush() const;
  void invalidate() const;

 private:
  Buffer() = default;
  static Buffer create(GpuContext& context, VkDeviceSize size,
                       VkBufferUsageFlags usage,
                       VmaAllocationCreateFlags flags);
  void destroy() noexcept;

  VmaAllocator allocator_ = VK_NULL_HANDLE;
  VkBuffer buffer_ = VK_NULL_HANDLE;
  VmaAllocation allocation_ = VK_NULL_HANDLE;
  VkDeviceSize size_ = 0;
  void* mapped_ = nullptr;
};

}  // namespace ckmpm
