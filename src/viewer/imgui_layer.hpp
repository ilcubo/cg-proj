#pragma once

#include <volk.h>

#include <cstdint>
#include <memory>
#include <vector>

struct SDL_Window;
union SDL_Event;
struct ImGuiStyle;

namespace ckmpm {

class GpuContext;

// Dear ImGui with the SDL3 platform backend and the Vulkan renderer backend
// (dynamic rendering, own descriptor pool). One instance per process.
class ImGuiLayer {
 public:
  // Throws std::runtime_error on failure. `frames_in_flight` sizes ImGui's
  // per-frame vertex/index buffer ring.
  ImGuiLayer(GpuContext& context, SDL_Window* window, VkFormat color_format,
             uint32_t frames_in_flight);
  ~ImGuiLayer();
  ImGuiLayer(const ImGuiLayer&) = delete;
  ImGuiLayer& operator=(const ImGuiLayer&) = delete;

  // Base font size in points at scale 1 (the embedded Roboto Medium font).
  static constexpr float kBaseFontSize = 16.0F;

  // The window's UI content scale: the display scale (e.g. 1.5 for 150 %)
  // divided by the pixel density, because ImGui works in window points.
  static float content_scale(SDL_Window* window);
  // Scales fonts and spacing by content_scale * user_scale (call between
  // frames; does nothing if both are unchanged).
  void set_scale(float content_scale, float user_scale);

  void process_event(const SDL_Event& event);
  void new_frame();  // then build windows with ImGui::...
  void end_frame();  // ImGui::Render()
  // Records draw commands; call inside vkCmdBeginRendering on a `color_format`
  // target.
  void record(VkCommandBuffer cmd);

 private:
  VkDevice device_ = VK_NULL_HANDLE;
  VkDescriptorPool pool_ = VK_NULL_HANDLE;
  std::vector<uint8_t> font_bytes_;  // must outlive ImGui::DestroyContext()
  bool context_created_ = false;
  bool sdl_initialized_ = false;
  bool vulkan_initialized_ = false;
  std::unique_ptr<ImGuiStyle> base_style_;  // the theme at scale 1
  float content_scale_ = 0.0F;
  float user_scale_ = 0.0F;
};

}  // namespace ckmpm
