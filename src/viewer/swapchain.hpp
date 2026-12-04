#pragma once

#include <volk.h>

#include <cstdint>
#include <span>
#include <vector>

namespace ckmpm {

class GpuContext;

// The window's swapchain (built with vk-bootstrap), its image views, and one
// "render finished" semaphore per swapchain image (the semaphore a present waits on must
// not be reused until that image is acquired again, so it is per image, not per frame).
class Swapchain {
  public:
    // Throws std::runtime_error on failure.
    Swapchain(GpuContext &context, uint32_t width, uint32_t height, VkPresentModeKHR present_mode);
    ~Swapchain();
    Swapchain(const Swapchain &) = delete;
    Swapchain &operator=(const Swapchain &) = delete;

    // Rebuilds for a new size and/or present mode. The caller must make sure the device is
    // idle. Falls back to FIFO when `present_mode` is not supported.
    void recreate(uint32_t width, uint32_t height, VkPresentModeKHR present_mode);

    VkSwapchainKHR handle() const { return swapchain_; }
    VkFormat format() const { return format_; }
    VkExtent2D extent() const { return extent_; }
    VkPresentModeKHR present_mode() const { return present_mode_; }
    uint32_t image_count() const { return static_cast<uint32_t>(images_.size()); }
    VkImage image(uint32_t index) const { return images_[index]; }
    VkImageView view(uint32_t index) const { return views_[index]; }
    VkSemaphore render_finished(uint32_t index) const { return render_finished_[index]; }
    // Present modes the surface supports, in the order FIFO, MAILBOX, IMMEDIATE.
    std::span<const VkPresentModeKHR> supported_present_modes() const { return supported_modes_; }

  private:
    void build(uint32_t width, uint32_t height, VkPresentModeKHR present_mode);
    void destroy_views();

    GpuContext &context_;
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;
    VkFormat format_ = VK_FORMAT_UNDEFINED;
    VkExtent2D extent_{0, 0};
    VkPresentModeKHR present_mode_ = VK_PRESENT_MODE_FIFO_KHR;
    std::vector<VkImage> images_;
    std::vector<VkImageView> views_;
    // Only grows: semaphores are kept across recreation (a destroyed swapchain's pending
    // presents may still reference them) and freed in the destructor.
    std::vector<VkSemaphore> render_finished_;
    std::vector<VkPresentModeKHR> supported_modes_;
};

// "FIFO", "MAILBOX", "IMMEDIATE", ...
const char *present_mode_name(VkPresentModeKHR mode);

} // namespace ckmpm
