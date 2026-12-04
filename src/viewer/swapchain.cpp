#include "viewer/swapchain.hpp"

#include "gpu/context.hpp"

#include <VkBootstrap.h>

#include <algorithm>
#include <format>
#include <stdexcept>
#include <string>

namespace ckmpm {

const char *present_mode_name(VkPresentModeKHR mode) {
    switch (mode) {
    case VK_PRESENT_MODE_FIFO_KHR:
        return "FIFO";
    case VK_PRESENT_MODE_FIFO_RELAXED_KHR:
        return "FIFO_RELAXED";
    case VK_PRESENT_MODE_MAILBOX_KHR:
        return "MAILBOX";
    case VK_PRESENT_MODE_IMMEDIATE_KHR:
        return "IMMEDIATE";
    default:
        return "other";
    }
}

Swapchain::Swapchain(GpuContext &context, uint32_t width, uint32_t height,
                     VkPresentModeKHR present_mode)
    : context_(context) {
    uint32_t count = 0;
    vkGetPhysicalDeviceSurfacePresentModesKHR(context.physical_device(), context.surface(), &count,
                                              nullptr);
    std::vector<VkPresentModeKHR> modes(count);
    vkGetPhysicalDeviceSurfacePresentModesKHR(context.physical_device(), context.surface(), &count,
                                              modes.data());
    for (VkPresentModeKHR m :
         {VK_PRESENT_MODE_FIFO_KHR, VK_PRESENT_MODE_MAILBOX_KHR, VK_PRESENT_MODE_IMMEDIATE_KHR}) {
        if (m == VK_PRESENT_MODE_FIFO_KHR || std::ranges::contains(modes, m)) {
            supported_modes_.push_back(m); // FIFO is always supported
        }
    }
    build(width, height, present_mode);
}

Swapchain::~Swapchain() {
    const VkDevice device = context_.device();
    destroy_views();
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device, swapchain_, nullptr);
    }
    for (VkSemaphore s : render_finished_) {
        vkDestroySemaphore(device, s, nullptr);
    }
}

void Swapchain::recreate(uint32_t width, uint32_t height, VkPresentModeKHR present_mode) {
    build(width, height, present_mode);
}

void Swapchain::destroy_views() {
    for (VkImageView v : views_) {
        vkDestroyImageView(context_.device(), v, nullptr);
    }
    views_.clear();
    images_.clear();
}

void Swapchain::build(uint32_t width, uint32_t height, VkPresentModeKHR present_mode) {
    const VkDevice device = context_.device();

    // UNORM, not SRGB: ImGui's colours are already gamma-encoded.
    vkb::SwapchainBuilder builder(context_.physical_device(), device, context_.surface(),
                                  context_.queue_family(), context_.queue_family());
    builder.set_desired_format({VK_FORMAT_B8G8R8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR})
        .add_fallback_format({VK_FORMAT_R8G8B8A8_UNORM, VK_COLOR_SPACE_SRGB_NONLINEAR_KHR})
        .set_desired_present_mode(present_mode)
        .add_fallback_present_mode(VK_PRESENT_MODE_FIFO_KHR)
        .set_desired_extent(width, height)
        .set_image_usage_flags(VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT)
        .set_old_swapchain(swapchain_);
    auto built = builder.build();
    if (!built) {
        std::string msg = std::format("cannot create swapchain: {}", built.error().message());
        if (built.vk_result() != VK_SUCCESS) {
            msg += std::format(" ({})", vk_result_name(built.vk_result()));
        }
        throw std::runtime_error(msg);
    }

    // The old swapchain is retired by the new one; the caller has idled the device.
    destroy_views();
    if (swapchain_ != VK_NULL_HANDLE) {
        vkDestroySwapchainKHR(device, swapchain_, nullptr);
    }
    swapchain_ = built->swapchain;
    if (format_ != VK_FORMAT_UNDEFINED && built->image_format != format_) {
        // Pipelines (ImGui's included) are built for the first format.
        throw std::runtime_error("swapchain format changed on recreation");
    }
    format_ = built->image_format;
    extent_ = built->extent;
    present_mode_ = built->present_mode;

    auto images_and_views = built->get_images_and_image_views();
    if (!images_and_views) {
        throw std::runtime_error(
            std::format("cannot get swapchain images: {}", images_and_views.error().message()));
    }
    images_ = std::move(images_and_views->first);
    views_ = std::move(images_and_views->second);

    VkSemaphoreCreateInfo semaphore_info{};
    semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
    while (render_finished_.size() < images_.size()) {
        VkSemaphore s = VK_NULL_HANDLE;
        if (VkResult r = vkCreateSemaphore(device, &semaphore_info, nullptr, &s); r != VK_SUCCESS) {
            throw std::runtime_error(
                std::format("vkCreateSemaphore failed ({})", vk_result_name(r)));
        }
        render_finished_.push_back(s);
    }
}

} // namespace ckmpm
