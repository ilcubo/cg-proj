#include "gpu/buffer.hpp"

#include "gpu/context.hpp"
#include "gpu/vk_check.hpp"

#include <utility>

namespace ckmpm {

Buffer Buffer::create(GpuContext& context, VkDeviceSize size,
                      VkBufferUsageFlags usage,
                      VmaAllocationCreateFlags flags) {
  VkBufferCreateInfo buffer_info{};
  buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
  buffer_info.size = size;
  buffer_info.usage = usage;
  VmaAllocationCreateInfo alloc_info{};
  alloc_info.usage = VMA_MEMORY_USAGE_AUTO;
  alloc_info.flags = flags;

  Buffer buffer;
  buffer.allocator_ = context.allocator();
  buffer.size_ = size;
  VmaAllocationInfo info{};
  vk_check(vmaCreateBuffer(buffer.allocator_, &buffer_info, &alloc_info,
                           &buffer.buffer_, &buffer.allocation_, &info),
           "vmaCreateBuffer");
  buffer.mapped_ = info.pMappedData;
  return buffer;
}

Buffer Buffer::device_local(GpuContext& context, VkDeviceSize size,
                            VkBufferUsageFlags usage, bool dedicated) {
  return create(context, size,
                usage | VK_BUFFER_USAGE_TRANSFER_SRC_BIT |
                    VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                dedicated ? VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT : 0);
}

Buffer Buffer::host_visible(GpuContext& context, VkDeviceSize size,
                            VkBufferUsageFlags usage) {
  return create(context, size, usage,
                VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT |
                    VMA_ALLOCATION_CREATE_MAPPED_BIT);
}

Buffer::~Buffer() { destroy(); }

Buffer::Buffer(Buffer&& other) noexcept
    : allocator_(std::exchange(other.allocator_, VK_NULL_HANDLE)),
      buffer_(std::exchange(other.buffer_, VK_NULL_HANDLE)),
      allocation_(std::exchange(other.allocation_, VK_NULL_HANDLE)),
      size_(std::exchange(other.size_, 0)),
      mapped_(std::exchange(other.mapped_, nullptr)) {}

Buffer& Buffer::operator=(Buffer&& other) noexcept {
  if (this != &other) {
    destroy();
    allocator_ = std::exchange(other.allocator_, VK_NULL_HANDLE);
    buffer_ = std::exchange(other.buffer_, VK_NULL_HANDLE);
    allocation_ = std::exchange(other.allocation_, VK_NULL_HANDLE);
    size_ = std::exchange(other.size_, 0);
    mapped_ = std::exchange(other.mapped_, nullptr);
  }
  return *this;
}

void Buffer::destroy() noexcept {
  if (buffer_ != VK_NULL_HANDLE) {
    vmaDestroyBuffer(allocator_, buffer_, allocation_);
  }
  buffer_ = VK_NULL_HANDLE;
  allocation_ = VK_NULL_HANDLE;
  mapped_ = nullptr;
  size_ = 0;
}

void Buffer::flush() const {
  vk_check(vmaFlushAllocation(allocator_, allocation_, 0, VK_WHOLE_SIZE),
           "vmaFlushAllocation");
}

void Buffer::invalidate() const {
  vk_check(vmaInvalidateAllocation(allocator_, allocation_, 0, VK_WHOLE_SIZE),
           "vmaInvalidateAllocation");
}

}  // namespace ckmpm
