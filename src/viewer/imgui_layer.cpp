#include "viewer/imgui_layer.hpp"

#include "gpu/context.hpp"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <SDL3/SDL.h>

#include <array>
#include <cstdio>
#include <format>
#include <print>
#include <stdexcept>

namespace ckmpm {

namespace {

void check_imgui_vk(VkResult r) {
    if (r < 0) { // ImGui cannot recover; report and let the validation layer say more
        std::println(stderr, "ckmpm: imgui vulkan backend: {}", vk_result_name(r));
    }
}

} // namespace

ImGuiLayer::ImGuiLayer(GpuContext &context, SDL_Window *window, VkFormat color_format,
                       uint32_t frames_in_flight)
    : device_(context.device()) {
    // The Vulkan backend (v1.93) uses separate sampled-image and sampler descriptors.
    const std::array sizes = {
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE, .descriptorCount = 16},
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_SAMPLER, .descriptorCount = 4},
        VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                             .descriptorCount = 16},
    };
    VkDescriptorPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
    pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
    pool_info.maxSets = 36;
    pool_info.poolSizeCount = static_cast<uint32_t>(sizes.size());
    pool_info.pPoolSizes = sizes.data();
    if (const VkResult r = vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool_);
        r != VK_SUCCESS) {
        throw std::runtime_error(
            std::format("vkCreateDescriptorPool (imgui) failed ({})", vk_result_name(r)));
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    context_created_ = true;
    ImGuiIO &io = ImGui::GetIO();
    io.IniFilename = nullptr; // no imgui.ini next to the executable
    ImGui::StyleColorsDark();

    if (!ImGui_ImplSDL3_InitForVulkan(window)) {
        throw std::runtime_error("ImGui_ImplSDL3_InitForVulkan failed");
    }
    sdl_initialized_ = true;

    ImGui_ImplVulkan_InitInfo info{};
    info.ApiVersion = VK_API_VERSION_1_3;
    info.Instance = context.instance();
    info.PhysicalDevice = context.physical_device();
    info.Device = device_;
    info.QueueFamily = context.queue_family();
    info.Queue = context.queue();
    info.DescriptorPool = pool_;
    info.MinImageCount = 2;
    info.ImageCount = frames_in_flight < 2 ? 2 : frames_in_flight;
    info.UseDynamicRendering = true;
    info.PipelineInfoMain.PipelineRenderingCreateInfo.sType =
        VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO;
    info.PipelineInfoMain.PipelineRenderingCreateInfo.colorAttachmentCount = 1;
    info.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats = &color_format;
    info.CheckVkResultFn = &check_imgui_vk;
    if (!ImGui_ImplVulkan_Init(&info)) {
        throw std::runtime_error("ImGui_ImplVulkan_Init failed");
    }
    vulkan_initialized_ = true;
}

ImGuiLayer::~ImGuiLayer() {
    if (vulkan_initialized_) {
        ImGui_ImplVulkan_Shutdown();
    }
    if (sdl_initialized_) {
        ImGui_ImplSDL3_Shutdown();
    }
    if (context_created_) {
        ImGui::DestroyContext();
    }
    if (pool_ != VK_NULL_HANDLE) {
        vkDestroyDescriptorPool(device_, pool_, nullptr);
    }
}

// These forward to Dear ImGui's global context, which this object owns: they are members (not
// static) so they can only be called while the layer exists.
// NOLINTBEGIN(readability-convert-member-functions-to-static)
void ImGuiLayer::process_event(const SDL_Event &event) { ImGui_ImplSDL3_ProcessEvent(&event); }

void ImGuiLayer::new_frame() {
    ImGui_ImplVulkan_NewFrame();
    ImGui_ImplSDL3_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::end_frame() { ImGui::Render(); }

void ImGuiLayer::record(VkCommandBuffer cmd) {
    ImGui_ImplVulkan_RenderDrawData(ImGui::GetDrawData(), cmd);
}
// NOLINTEND(readability-convert-member-functions-to-static)

} // namespace ckmpm
