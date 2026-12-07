#pragma once

// The viewer's Dear ImGui interface: control panel, presentation overlay,
// help window, notifications and keyboard shortcuts. The panel only edits
// UiState and fills UiRequests; the frame loop (viewer.cpp) applies them
// (rebuilds, uploads), so the scripted --exercise-ui run takes the same path.
// Layout and behaviour: docs/methods/viewer-ui.md.

#include "viewer/demo_state.hpp"
#include "viewer/point_renderer.hpp"

#include <volk.h>

#include <cstdint>
#include <optional>
#include <string>

namespace ckmpm {

class FrameStats;
class GpuContext;
class GpuSimulator;
class Swapchain;

// What the user asked for this frame; the loop applies and clears it.
struct UiRequests {
  std::optional<SimSetup> setup;   // rebuild with this setup (restarts)
  std::optional<LiveParams> live;  // apply to the running simulation
  bool restart = false;            // back to the scene's initial state
  bool step = false;               // run one frame of substeps while paused
  bool reset_camera = false;
  bool toggle_fullscreen = false;
  bool clear_log = false;
  float orbit_yaw = 0.0F;  // keyboard camera, radians this frame
  float orbit_pitch = 0.0F;
  float zoom = 0.0F;  // wheel notches this frame
};

// Panel state that persists across frames.
struct UiState {
  bool paused = false;
  uint32_t substeps = kDefaultSubstepsPerFrame;
  bool presentation = false;  // panels hidden, overlay and larger fonts
  bool show_help = false;
  bool auto_rotate = false;
  float rotate_speed = 0.3F;  // rad/s
  float point_pixels = kDefaultPointPixels;
  float ui_scale = 1.0F;     // on top of the display's content scale
  SimSetup setup;            // what the setup widgets show
  LiveParams live;           // what the material widgets show
  std::string error;         // the last failed change, until the next one
  std::string toast;         // short notification shown on top
  bool toast_error = false;  // draw the toast in the error colour
  double toast_until = 0.0;  // ImGui::GetTime() when it disappears
  // Window size and font size the panel was last laid out for.
  float layout_width = 0.0F;
  float layout_height = 0.0F;
  float layout_em = 0.0F;

  // Effective UI scale factor (presentation mode enlarges everything).
  [[nodiscard]] float effective_ui_scale() const {
    return ui_scale * (presentation ? kPresentationScale : 1.0F);
  }
  static constexpr float kPresentationScale = 1.5F;
};

// Shows `text` for a few seconds at the top of the window.
void show_toast(UiState& state, std::string text, bool error = false);

// Read-only inputs of the panel.
struct UiView {
  const GpuContext* ctx;
  const Swapchain* swapchain;
  const FrameStats* stats;
  const SessionLog* log;
  const GpuSimulator* sim;
  const SimSetup* active;  // the setup the running simulation was built with
};

// Keyboard shortcuts (ignored while an ImGui text field has focus). Call
// between ImGuiLayer::new_frame() and build_ui().
void handle_shortcuts(UiState& state, UiRequests& requests);

// Builds every ImGui window for this frame.
void build_ui(const UiView& view, UiState& state, UiRequests& requests,
              VkPresentModeKHR& requested_mode);

}  // namespace ckmpm
