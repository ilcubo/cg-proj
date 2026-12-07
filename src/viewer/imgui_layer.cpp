#include "viewer/imgui_layer.hpp"

#include "gpu/context.hpp"

#include <ckmpm/fonts.hpp>

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <SDL3/SDL.h>

#include <array>
#include <cstdio>
#include <format>
#include <memory>
#include <print>
#include <stdexcept>

namespace ckmpm {

namespace {

// Dark theme with subtle slate surfaces so Q blue and CK orange carry the
// visual emphasis.
void apply_theme(ImGuiStyle& style) {
  ImGui::StyleColorsDark(&style);
  style.WindowRounding = 6.0F;
  style.ChildRounding = 4.0F;
  style.FrameRounding = 4.0F;
  style.PopupRounding = 4.0F;
  style.GrabRounding = 4.0F;
  style.TabRounding = 4.0F;
  style.ScrollbarRounding = 6.0F;
  style.WindowBorderSize = 1.0F;
  style.FrameBorderSize = 0.0F;
  style.WindowPadding = ImVec2(10.0F, 8.0F);
  style.FramePadding = ImVec2(6.0F, 4.0F);
  style.ItemSpacing = ImVec2(7.0F, 5.0F);
  style.CellPadding = ImVec2(4.0F, 3.0F);
  style.WindowTitleAlign = ImVec2(0.0F, 0.5F);
  ImVec4* c = style.Colors;
  c[ImGuiCol_WindowBg] = ImVec4(0.085F, 0.095F, 0.115F, 0.94F);
  c[ImGuiCol_PopupBg] = ImVec4(0.10F, 0.11F, 0.135F, 0.98F);
  c[ImGuiCol_Border] = ImVec4(0.20F, 0.23F, 0.28F, 0.70F);
  c[ImGuiCol_TitleBg] = ImVec4(0.085F, 0.095F, 0.115F, 1.0F);
  c[ImGuiCol_TitleBgActive] = ImVec4(0.11F, 0.13F, 0.16F, 1.0F);
  c[ImGuiCol_FrameBg] = ImVec4(0.15F, 0.17F, 0.21F, 1.0F);
  c[ImGuiCol_FrameBgHovered] = ImVec4(0.20F, 0.23F, 0.29F, 1.0F);
  c[ImGuiCol_FrameBgActive] = ImVec4(0.24F, 0.28F, 0.35F, 1.0F);
  // Collapsible section headers stay quiet so action buttons and Q/CK stand
  // out.
  c[ImGuiCol_Header] = ImVec4(0.13F, 0.15F, 0.19F, 0.90F);
  c[ImGuiCol_HeaderHovered] = ImVec4(0.18F, 0.21F, 0.27F, 1.0F);
  c[ImGuiCol_HeaderActive] = ImVec4(0.22F, 0.26F, 0.34F, 1.0F);
  c[ImGuiCol_Button] = ImVec4(0.19F, 0.23F, 0.30F, 1.0F);
  c[ImGuiCol_ButtonHovered] = ImVec4(0.25F, 0.30F, 0.39F, 1.0F);
  c[ImGuiCol_ButtonActive] = ImVec4(0.29F, 0.36F, 0.47F, 1.0F);
  c[ImGuiCol_CheckMark] = ImVec4(0.55F, 0.75F, 1.0F, 1.0F);
  c[ImGuiCol_SliderGrab] = ImVec4(0.45F, 0.62F, 0.88F, 1.0F);
  c[ImGuiCol_SliderGrabActive] = ImVec4(0.55F, 0.75F, 1.0F, 1.0F);
  c[ImGuiCol_Separator] = ImVec4(0.22F, 0.25F, 0.30F, 0.85F);
  c[ImGuiCol_TableHeaderBg] = ImVec4(0.13F, 0.15F, 0.19F, 1.0F);
  c[ImGuiCol_PlotLines] = ImVec4(0.55F, 0.75F, 1.0F, 1.0F);
}

void check_imgui_vk(VkResult r) {
  if (r < 0) {  // ImGui cannot recover; report and let the validation layer say
                // more
    std::println(stderr, "ckmpm: imgui vulkan backend: {}", vk_result_name(r));
  }
}

}  // namespace

ImGuiLayer::ImGuiLayer(GpuContext& context, SDL_Window* window,
                       VkFormat color_format, uint32_t frames_in_flight)
    : device_(context.device()) {
  // The Vulkan backend (v1.93) uses separate sampled-image and sampler
  // descriptors.
  const std::array sizes = {
      VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
                           .descriptorCount = 16},
      VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_SAMPLER,
                           .descriptorCount = 4},
      VkDescriptorPoolSize{.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                           .descriptorCount = 16},
  };
  VkDescriptorPoolCreateInfo pool_info{};
  pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
  pool_info.flags = VK_DESCRIPTOR_POOL_CREATE_FREE_DESCRIPTOR_SET_BIT;
  pool_info.maxSets = 36;
  pool_info.poolSizeCount = static_cast<uint32_t>(sizes.size());
  pool_info.pPoolSizes = sizes.data();
  if (const VkResult r =
          vkCreateDescriptorPool(device_, &pool_info, nullptr, &pool_);
      r != VK_SUCCESS) {
    throw std::runtime_error(std::format(
        "vkCreateDescriptorPool (imgui) failed ({})", vk_result_name(r)));
  }

  IMGUI_CHECKVERSION();
  ImGui::CreateContext();
  context_created_ = true;
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;  // no imgui.ini next to the executable

  // Embedded proportional sans (Roboto Medium): supports Greek/superscript
  // glyphs and uniform tabular figure widths, loaded dynamically on demand.
  font_bytes_.assign(fonts::Roboto_Medium_ttf.begin(),
                     fonts::Roboto_Medium_ttf.end());
  ImFontConfig font_cfg{};
  font_cfg.FontDataOwnedByAtlas = false;
  font_cfg.OversampleH = 2;
  font_cfg.OversampleV = 2;
  if (io.Fonts->AddFontFromMemoryTTF(font_bytes_.data(),
                                     static_cast<int>(font_bytes_.size()), 0.0F,
                                     &font_cfg) == nullptr) {
    io.Fonts->AddFontDefaultVector();
  }

  base_style_ = std::make_unique<ImGuiStyle>();
  apply_theme(*base_style_);
  base_style_->FontSizeBase = kBaseFontSize;
  ImGui::GetStyle() = *base_style_;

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
  info.PipelineInfoMain.PipelineRenderingCreateInfo.pColorAttachmentFormats =
      &color_format;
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

float ImGuiLayer::content_scale(SDL_Window* window) {
  const float display = SDL_GetWindowDisplayScale(window);
  const float density = SDL_GetWindowPixelDensity(window);
  if (!(display > 0.0F) || !(density > 0.0F)) {
    return 1.0F;
  }
  return display / density;
}

void ImGuiLayer::set_scale(float content_scale, float user_scale) {
  if (content_scale == content_scale_ && user_scale == user_scale_) {
    return;
  }
  content_scale_ = content_scale;
  user_scale_ = user_scale;
  ImGuiStyle& style = ImGui::GetStyle();
  style = *base_style_;
  style.ScaleAllSizes(content_scale * user_scale);
  style.FontSizeBase = kBaseFontSize;
  style.FontScaleDpi = content_scale;
  style.FontScaleMain = user_scale;
}

// These forward to Dear ImGui's global context, which this object owns: they
// are members (not static) so they can only be called while the layer exists.
// NOLINTBEGIN(readability-convert-member-functions-to-static)
void ImGuiLayer::process_event(const SDL_Event& event) {
  ImGui_ImplSDL3_ProcessEvent(&event);
}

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

}  // namespace ckmpm
