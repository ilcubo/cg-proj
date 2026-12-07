#pragma once

// The viewer's Dear ImGui interface: control panel, presentation overlay,
// help window, rebuild scrim, notifications and keyboard shortcuts. The panel
// only edits UiState and fills UiRequests; the frame loop (viewer.cpp) applies
// them (rebuilds, uploads), so the scripted --exercise-ui run takes the same
// path. Layout and behaviour: docs/methods/viewer-ui.md.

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
  float point_pixels = kViewerDefaultPointPixels;
  float ui_scale = 1.0F;     // on top of the display's content scale
  SimSetup setup;            // what the setup widgets show
  LiveParams live;           // what the material widgets show
  std::string error;         // human-readable last failed change
  std::string error_detail;  // raw internal error shown in tooltip
  std::string toast;         // short notification shown on top
  bool toast_error = false;  // draw the toast in the error colour
  double toast_until = 0.0;  // ImGui::GetTime() when it disappears
  // Two-tap confirmation state when keys 1-8 would discard custom material.
  std::string pending_scene_key;
  double pending_scene_until = 0.0;
  // Fraction [0, 1) of viewport width occupied by the left panel (0 when
  // hidden), used as the camera's principal-point offset so the 3D view centres
  // in the free area.
  float panel_right_frac = 0.0F;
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
  const GpuContext* ctx = nullptr;
  const Swapchain* swapchain = nullptr;
  const FrameStats* stats = nullptr;
  const SessionLog* log = nullptr;
  const GpuSimulator* sim = nullptr;
  const SimSetup* active = nullptr;      // setup of the running simulation
  const SimSetup* rebuilding = nullptr;  // non-null on the pre-rebuild frame
};

// Keyboard shortcuts (ignored while an ImGui text field has focus). Call
// between ImGuiLayer::new_frame() and build_ui().
void handle_shortcuts(UiState& state, UiRequests& requests);

// Builds every ImGui window for this frame.
void build_ui(const UiView& view, UiState& state, UiRequests& requests,
              VkPresentModeKHR& requested_mode);

}  // namespace ckmpm
