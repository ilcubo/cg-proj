#pragma once

#include <volk.h>

#include <cstdint>

struct SDL_Window;
union SDL_Event;

namespace ckmpm {

class GpuContext;

// Dear ImGui with the SDL3 platform backend and the Vulkan renderer backend (dynamic
// rendering, own descriptor pool). One instance per process.
class ImGuiLayer {
  public:
    // Throws std::runtime_error on failure. `frames_in_flight` sizes ImGui's per-frame
    // vertex/index buffer ring.
    ImGuiLayer(GpuContext &context, SDL_Window *window, VkFormat color_format,
               uint32_t frames_in_flight);
    ~ImGuiLayer();
    ImGuiLayer(const ImGuiLayer &) = delete;
    ImGuiLayer &operator=(const ImGuiLayer &) = delete;

    void process_event(const SDL_Event &event);
    void new_frame(); // then build windows with ImGui::...
    void end_frame(); // ImGui::Render()
    // Records draw commands; call inside vkCmdBeginRendering on a `color_format` target.
    void record(VkCommandBuffer cmd);

  private:
    VkDevice device_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    bool context_created_ = false;
    bool sdl_initialized_ = false;
    bool vulkan_initialized_ = false;
};

} // namespace ckmpm
