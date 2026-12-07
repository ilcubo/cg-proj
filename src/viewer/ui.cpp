#include "viewer/ui.hpp"

#include "gpu/context.hpp"
#include "sim/gpu_simulator.hpp"
#include "sim/scene.hpp"
#include "viewer/frame_stats.hpp"
#include "viewer/swapchain.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace ckmpm {

namespace {

constexpr ImVec4 kQColor{0.40F, 0.72F, 1.00F, 1.0F};
constexpr ImVec4 kCkColor{1.00F, 0.62F, 0.25F, 1.0F};
constexpr ImVec4 kLiveColor{0.45F, 0.85F, 0.50F, 1.0F};
constexpr ImVec4 kRestartColor{1.00F, 0.78F, 0.35F, 1.0F};
constexpr ImVec4 kErrorColor{1.00F, 0.42F, 0.42F, 1.0F};
constexpr ImVec4 kMutedColor{0.62F, 0.65F, 0.70F, 1.0F};
constexpr double kToastSeconds = 2.5;
constexpr std::array<uint32_t, 6> kCellPresets{16, 32, 48, 64, 96, 128};
constexpr std::array<uint32_t, 5> kCoopWidths{8, 16, 32, 64, 128};
constexpr std::array<Strategy, 4> kStrategies{Strategy::GLink, Strategy::GCoop,
                                              Strategy::GCser, Strategy::SAtom};
// Keyboard camera speed (rad/s) and the size of the panel (in font heights).
constexpr float kKeyOrbitSpeed = 1.2F;
// Panel width in font heights (what its widgets need); the background is
// slightly translucent so particles behind it stay visible.
constexpr float kPanelWidthEm = 22.0F;
constexpr float kPanelAlpha = 0.86F;

ImVec4 kernel_color(Kernel kernel) {
  return kernel == Kernel::Compact ? kCkColor : kQColor;
}

// 65536 -> "65,536".
std::string grouped(uint64_t n) {
  std::string digits = std::to_string(n);
  std::string out;
  const std::size_t len = digits.size();
  for (std::size_t i = 0; i < len; ++i) {
    if (i != 0 && (len - i) % 3 == 0) {
      out += ',';
    }
    out += digits[i];
  }
  return out;
}

// Text wraps at the window edge (in the panel) or at the wrap position the
// overlay pushed (auto-resizing windows need an explicit one).
void text(const std::string& s) { ImGui::TextWrapped("%s", s.c_str()); }

void colored(const ImVec4& color, const std::string& s) {
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextWrapped("%s", s.c_str());
  ImGui::PopStyleColor();
}

// Table cells do not wrap (fixed-fit columns size to their text).
void cell(const ImVec4& color, const std::string& s) {
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextUnformatted(s.c_str());
  ImGui::PopStyleColor();
}

// Wrap position for auto-resizing overlays, `em` font heights wide.
void push_overlay_wrap(float em) {
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + (em * ImGui::GetFontSize()));
}

void muted_wrapped(const std::string& s) {
  ImGui::PushStyleColor(ImGuiCol_Text, kMutedColor);
  ImGui::TextWrapped("%s", s.c_str());
  ImGui::PopStyleColor();
}

void tooltip(const char* s) { ImGui::SetItemTooltip("%s", s); }

// Requests a rebuild with `next`. A new scene starts from its own material.
void request_setup(UiState& state, UiRequests& requests, const SimSetup& next) {
  if (next == state.setup) {
    return;
  }
  if (next.scene != state.setup.scene) {
    state.live = scene_default_live(next.scene);
  }
  state.setup = next;
  requests.setup = next;
}

void request_live(UiState& state, UiRequests& requests) {
  if (auto error = check_live(state.live)) {
    state.error = std::move(*error);
    return;
  }
  requests.live = state.live;
}

// The PAUSED badge shows the state, so no toast.
void toggle_pause(UiState& state) { state.paused = !state.paused; }

void step_once(UiState& state, UiRequests& requests) {
  state.paused = true;
  requests.step = true;
}

void toggle_presentation(UiState& state) {
  state.presentation = !state.presentation;
  show_toast(state, state.presentation
                        ? "Presentation mode (Tab or P: show panels)"
                        : "Panels shown");
}

// --- panel sections ----------------------------------------------------------

void section_status(const UiView& v, UiState& s, UiRequests& r) {
  const Derived& d = v.sim->derived();
  colored(kernel_color(v.active->kernel), kernel_long(v.active->kernel));
  text(std::format("{}  |  {}^3 grid  |  {} particles", v.active->scene,
                   v.active->cells, grouped(v.sim->num_particles())));
  ImGui::SetItemTooltip(
      "%s", std::string(scene_description(v.active->scene)).c_str());
  text(std::format("t = {:.3f} s   step {}   dt = {:.3g} s", v.sim->time(),
                   v.sim->step(), d.dt));
  if (v.ctx->validation_error_count() != 0) {
    colored(kErrorColor, std::format("{} Vulkan validation errors (see log)",
                                     v.ctx->validation_error_count()));
  }

  const float button = ImGui::GetFontSize() * 5.0F;
  if (ImGui::Button(s.paused ? "Play" : "Pause", ImVec2(button, 0.0F))) {
    toggle_pause(s);
  }
  tooltip("Run or freeze the simulation (Space)");
  ImGui::SameLine();
  if (ImGui::Button("Step", ImVec2(button, 0.0F))) {
    step_once(s, r);
  }
  tooltip("Pause and advance by one frame of substeps (. or N)");
  ImGui::SameLine();
  if (ImGui::Button("Restart", ImVec2(button, 0.0F))) {
    r.restart = true;
  }
  tooltip("Back to the scene's initial particles, keeping all settings (R)");

  int substeps = static_cast<int>(s.substeps);
  ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 7.5F);
  if (ImGui::SliderInt("Substeps/frame", &substeps, 1,
                       static_cast<int>(kMaxSubstepsPerFrame), "%d",
                       ImGuiSliderFlags_AlwaysClamp)) {
    s.substeps = static_cast<uint32_t>(substeps);
  }
  tooltip(
      "Simulation speed: substeps run per rendered frame (spec default 8; "
      "[ and ] keys)");
  const double frame_ms = v.stats->cpu_avg_ms();
  const double ratio =
      s.paused || frame_ms <= 0.0 ? 0.0 : s.substeps * d.dt * 1000.0 / frame_ms;
  muted_wrapped(std::format(
      "{:.2f} ms of simulated time per frame; simulated / real time {:.3f}",
      s.substeps * d.dt * 1000.0, ratio));
}

void section_setup(const UiView& v, UiState& s, UiRequests& r) {
  colored(kRestartColor, "Changes rebuild and restart the simulation");
  SimSetup next = s.setup;

  ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 5.0F);
  if (ImGui::BeginCombo("Scene", next.scene.c_str())) {
    int index = 1;
    for (const std::string_view name : scene_names()) {
      const std::string label = std::format("{}  ({})", name, index++);
      const bool selected = next.scene == name;
      if (ImGui::Selectable(label.c_str(), selected)) {
        next.scene = std::string(name);
      }
      ImGui::SetItemTooltip("%s", std::string(scene_description(name)).c_str());
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  tooltip("Initial particles and boundary conditions (keys 1-8)");
  muted_wrapped(std::string(scene_description(s.setup.scene)));

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Kernel");
  ImGui::SameLine(ImGui::GetFontSize() * 5.0F);
  ImGui::PushStyleColor(ImGuiCol_Text, kQColor);
  if (ImGui::RadioButton("Q quadratic", next.kernel == Kernel::Quadratic)) {
    next = with_kernel(next, Kernel::Quadratic);
  }
  ImGui::PopStyleColor();
  tooltip("Quadratic B-spline MLS-MPM: one grid, 3x3x3 nodes per particle (K)");
  ImGui::SameLine();
  ImGui::PushStyleColor(ImGuiCol_Text, kCkColor);
  if (ImGui::RadioButton("CK compact", next.kernel == Kernel::Compact)) {
    next = with_kernel(next, Kernel::Compact);
  }
  ImGui::PopStyleColor();
  tooltip(
      "CK-MPM: compact kernel on two staggered grids, 2x2x2 nodes per "
      "particle per grid (K)");

  ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 5.0F);
  if (ImGui::BeginCombo("P2G", strategy_label(next.strategy))) {
    for (const Strategy st : kStrategies) {
      const bool supported =
          st != Strategy::SAtom || v.ctx->float32_atomic_add();
      const ImGuiSelectableFlags flags =
          supported ? ImGuiSelectableFlags_None : ImGuiSelectableFlags_Disabled;
      if (ImGui::Selectable(strategy_label(st), next.strategy == st, flags)) {
        next.strategy = st;
      }
      ImGui::SetItemTooltip(
          "%s", supported
                    ? strategy_help(st)
                    : "Needs float atomic add, not supported on this GPU");
    }
    ImGui::EndCombo();
  }
  tooltip(strategy_help(next.strategy));

  if (next.strategy == Strategy::GCoop) {
    ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 5.0F);
    const std::string current = std::format("{} threads/node", next.coop_width);
    if (ImGui::BeginCombo("Width", current.c_str())) {
      for (const uint32_t w : kCoopWidths) {
        const std::string label = w == default_coop_width(next.kernel)
                                      ? std::format("{}  (default for {})", w,
                                                    kernel_short(next.kernel))
                                      : std::format("{}", w);
        if (ImGui::Selectable(label.c_str(), next.coop_width == w)) {
          next.coop_width = w;
        }
      }
      ImGui::EndCombo();
    }
    tooltip("G-coop workgroup width: threads that share one grid node");
  }

  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted("Cells");
  tooltip(
      "Grid cells per axis (dx = 1 m / cells); particle count grows with it");
  for (const uint32_t c : kCellPresets) {
    ImGui::SameLine();
    const bool active = next.cells == c;
    if (active) {
      ImGui::PushStyleColor(ImGuiCol_Button,
                            ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
    }
    if (ImGui::SmallButton(std::format("{}", c).c_str())) {
      next.cells = c;
    }
    if (active) {
      ImGui::PopStyleColor();
    }
    ImGui::SetItemTooltip("%s", std::format("{}^3 grid", c).c_str());
  }
  int cells = static_cast<int>(next.cells);
  ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 5.0F);
  ImGui::InputInt("Custom", &cells, 8, 16);
  // Applied when the field loses focus, not on every typed digit.
  if (ImGui::IsItemDeactivatedAfterEdit() ||
      (ImGui::IsItemEdited() && !ImGui::IsItemActive())) {
    next.cells = static_cast<uint32_t>(
        std::clamp(cells, static_cast<int>(kMinViewerCells),
                   static_cast<int>(kMaxViewerCells)));
  }
  tooltip("Any grid size from 8 to 256; applied on Enter");
  if (next.cells > 128) {
    colored(kRestartColor, "Above 128^3: large buffers, slow on laptop GPUs");
  }

  const Derived& d = v.sim->derived();
  muted_wrapped(std::format("{} grid{} of {}^3 nodes, dx = {:.4g} m",
                            d.num_grids, d.num_grids == 1 ? "" : "s",
                            d.nodes_per_axis, d.dx));
  if (!s.error.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text, kErrorColor);
    ImGui::TextWrapped("%s", s.error.c_str());
    ImGui::PopStyleColor();
  }
  request_setup(s, r, next);
}

bool slider_double(const char* label, double* value, double lo, double hi,
                   const char* format, bool log) {
  ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp;
  if (log) {
    flags |= ImGuiSliderFlags_Logarithmic;
  }
  return ImGui::SliderScalar(label, ImGuiDataType_Double, value, &lo, &hi,
                             format, flags);
}

void section_material(const UiView& v, UiState& s, UiRequests& r) {
  colored(kLiveColor, "Changes apply live, no restart");
  bool changed = false;
  const float width = -ImGui::GetFontSize() * 6.0F;

  ImGui::SetNextItemWidth(width);
  changed |= slider_double("E (Pa)", &s.live.E, 1e3, 1e8, "%.3g", true);
  tooltip("Young's modulus: stiffness of the material (higher = stiffer)");
  ImGui::SetNextItemWidth(width);
  changed |= slider_double("nu", &s.live.nu, 0.0, 0.49, "%.3f", false);
  tooltip("Poisson's ratio: 0.5 is incompressible (must stay below)");
  ImGui::SetNextItemWidth(width);
  changed |=
      slider_double("rho (kg/m^3)", &s.live.rho, 100.0, 20000.0, "%.0f", true);
  tooltip("Density: mass per volume (with E it sets the wave speed and dt)");
  ImGui::SetNextItemWidth(width);
  changed |=
      ImGui::DragScalarN("g (m/s^2)", ImGuiDataType_Double, &s.live.gravity.x,
                         3, 0.05F, nullptr, nullptr, "%.2f");
  tooltip("Gravity vector x, y, z (drag, or double-click to type)");
  if (ImGui::SmallButton("Earth")) {
    s.live.gravity = {0.0, -9.81, 0.0};
    changed = true;
  }
  tooltip("g = (0, -9.81, 0) m/s^2");
  ImGui::SameLine();
  if (ImGui::SmallButton("Zero-g")) {
    s.live.gravity = {0.0, 0.0, 0.0};
    changed = true;
  }
  tooltip("g = 0: only the initial velocities move the material");

  bool fixed_dt = s.live.dt_override.has_value();
  if (ImGui::Checkbox("Fixed dt", &fixed_dt)) {
    s.live.dt_override =
        fixed_dt ? std::optional<double>(v.sim->derived().dt) : std::nullopt;
    changed = true;
  }
  tooltip("Use a fixed time step instead of the CFL rule");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(width - (ImGui::GetFontSize() * 6.0F));
  if (s.live.dt_override) {
    double dt = *s.live.dt_override;
    if (slider_double("dt (s)", &dt, 1e-6, 1e-2, "%.3g", true)) {
      s.live.dt_override = dt;
      changed = true;
    }
    tooltip("Time step per substep; too large and the simulation explodes");
  } else {
    changed |= slider_double("CFL", &s.live.cfl, 0.05, 1.0, "%.2f", false);
    tooltip("dt = CFL * dx / wave speed; above about 0.5 it may explode");
  }
  const Derived& d = v.sim->derived();
  const double wave =
      std::sqrt((d.lambda + (2.0 * d.mu)) / v.sim->params().rho);
  muted_wrapped(
      std::format("dt = {:.3g} s, wave speed {:.3g} m/s", d.dt, wave));

  if (ImGui::Button("Reset to scene defaults")) {
    s.live = scene_default_live(v.active->scene);
    changed = true;
  }
  tooltip("Material, gravity and time step of the current scene");
  if (changed) {
    request_live(s, r);
  }
}

void pass_bars(const FrameStats& stats, Kernel kernel) {
  double max_ms = 0.0;
  for (const GpuStat& g : stats.gpu()) {
    if (g.sim) {
      max_ms = std::max(max_ms, g.avg_ms_per_substep);
    }
  }
  if (max_ms <= 0.0) {
    return;
  }
  if (!ImGui::BeginTable("passes", 2, ImGuiTableFlags_SizingFixedFit)) {
    return;
  }
  ImGui::TableSetupColumn("pass", ImGuiTableColumnFlags_WidthFixed,
                          ImGui::GetFontSize() * 6.5F);
  ImGui::TableSetupColumn("bar", ImGuiTableColumnFlags_WidthStretch);
  ImGui::PushStyleColor(ImGuiCol_PlotHistogram, kernel_color(kernel));
  for (const GpuStat& g : stats.gpu()) {
    if (!g.sim) {
      continue;
    }
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(g.name.c_str());
    ImGui::TableNextColumn();
    const std::string label = std::format("{:.4f} ms", g.avg_ms_per_substep);
    ImGui::ProgressBar(static_cast<float>(g.avg_ms_per_substep / max_ms),
                       ImVec2(-1.0F, 0.0F), label.c_str());
  }
  ImGui::PopStyleColor();
  ImGui::EndTable();
}

void section_performance(const UiView& v, const UiState& s) {
  const double cpu_ms = v.stats->cpu_avg_ms();
  text(std::format("Frame {:.2f} ms ({:.0f} fps)", cpu_ms,
                   cpu_ms > 0.0 ? 1000.0 / cpu_ms : 0.0));
  tooltip(
      "Frame interval on the CPU, including vsync waits (FIFO caps it at the "
      "display rate)");
  if (v.stats->sim_frames() == 0) {
    muted_wrapped(s.paused ? "Paused: no simulation passes are running."
                           : "Waiting for the first GPU timings...");
  } else {
    const double per_substep = v.stats->sim_ms_per_substep();
    colored(kernel_color(v.active->kernel),
            std::format("Simulation GPU {:.3f} ms/substep", per_substep));
    tooltip(
        "Sum of the simulation pass timers in a frame divided by its "
        "substeps (moving average)");
    ImGui::SameLine();
    text(std::format("({:.2f} ms/frame)", per_substep * s.substeps));
    const auto& h = v.stats->history();
    const auto count = static_cast<int>(v.stats->history_count());
    const float max_value = *std::max_element(h.begin(), h.begin() + count);
    ImGui::PlotLines("##history", h.data(), count,
                     static_cast<int>(v.stats->history_offset()),
                     "ms/substep, recent frames", 0.0F, max_value * 1.15F,
                     ImVec2(-1.0F, ImGui::GetFontSize() * 3.5F));
    tooltip("GPU time per substep over the last frames (0 at the bottom)");
    pass_bars(*v.stats, v.active->kernel);
  }
  for (const GpuStat& g : v.stats->gpu()) {
    if (!g.sim) {
      text(std::format("{}: {:.3f} ms/frame", g.name, g.avg_ms));
      ImGui::SetItemTooltip("%s", g.name == "points"
                                      ? "Drawing the particles and the wall box"
                                      : "Drawing this user interface");
    }
  }
  muted_wrapped(
      "Live timestamps around every pass (a small overhead). Benchmark "
      "numbers: docs/results/.");
}

void section_compare(const UiView& v, UiRequests& r) {
  const TimingEntry* self = v.log->find(*v.active);
  const TimingEntry* other = v.log->counterpart(*v.active);
  if (self != nullptr && other != nullptr &&
      (self->frames < kMinCompareFrames || other->frames < kMinCompareFrames)) {
    muted_wrapped(std::format(
        "Measuring: {} and {} of {} frames needed for a CK / Q ratio.",
        self->frames, other->frames, kMinCompareFrames));
  } else if (self != nullptr && other != nullptr) {
    const TimingEntry& q =
        v.active->kernel == Kernel::Quadratic ? *self : *other;
    const TimingEntry& ck =
        v.active->kernel == Kernel::Compact ? *self : *other;
    const double ratio = ck.mean_ms() / q.mean_ms();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25F);
    colored(ratio < 1.0 ? kLiveColor : kRestartColor,
            std::format("CK / Q = {:.2f}x GPU time per substep", ratio));
    ImGui::PopFont();
    muted_wrapped(std::format(
        "CK {:.3f} ms vs Q {:.3f} ms ({}, {}^3, {}); mean over {} and {} "
        "frames.",
        ck.mean_ms(), q.mean_ms(), v.active->scene, v.active->cells,
        strategy_label(v.active->strategy), ck.frames, q.frames));
  } else {
    muted_wrapped(std::format(
        "Press K to switch to {} with the same scene, grid and P2G strategy; "
        "the ratio appears here once both are measured.",
        kernel_short(v.active->kernel == Kernel::Compact ? Kernel::Quadratic
                                                         : Kernel::Compact)));
  }
  if (!v.log->entries().empty() &&
      ImGui::BeginTable("log", 3,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit |
                            ImGuiTableFlags_BordersInnerH)) {
    ImGui::TableSetupColumn("Setup");
    ImGui::TableSetupColumn("Scene");
    ImGui::TableSetupColumn("ms/substep");
    ImGui::TableHeadersRow();
    for (const TimingEntry& e : v.log->entries()) {
      ImGui::TableNextRow();
      if (e.setup == *v.active) {
        ImGui::TableSetBgColor(
            ImGuiTableBgTarget_RowBg1,
            ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.6F));
      }
      ImGui::TableNextColumn();
      cell(kernel_color(e.setup.kernel), setup_label(e.setup));
      ImGui::TableNextColumn();
      cell(ImGui::GetStyleColorVec4(ImGuiCol_Text), e.setup.scene);
      ImGui::SetItemTooltip(
          "%s", std::format("{} particles", grouped(e.particles)).c_str());
      ImGui::TableNextColumn();
      cell(ImGui::GetStyleColorVec4(ImGuiCol_Text),
           std::format("{:.4f}", e.mean_ms()));
      ImGui::SetItemTooltip("%s",
                            std::format("mean of {} frames", e.frames).c_str());
    }
    ImGui::EndTable();
    if (ImGui::SmallButton("Clear")) {
      r.clear_log = true;
    }
    tooltip("Forget the timings measured so far");
  }
}

void section_view(UiState& s, UiRequests& r) {
  const float width = -ImGui::GetFontSize() * 7.5F;
  ImGui::SetNextItemWidth(width);
  ImGui::SliderFloat("Point size (px)", &s.point_pixels, 1.0F, 8.0F, "%.1f",
                     ImGuiSliderFlags_AlwaysClamp);
  tooltip("On-screen size of each particle square");
  ImGui::Checkbox("Auto-rotate", &s.auto_rotate);
  tooltip("Slowly orbit the camera around the domain (A)");
  ImGui::SameLine();
  ImGui::SetNextItemWidth(width - (ImGui::GetFontSize() * 6.0F));
  ImGui::SliderFloat("Speed (rad/s)", &s.rotate_speed, -1.0F, 1.0F, "%.2f");
  tooltip("Auto-rotate speed; negative turns the other way");
  ImGui::SetNextItemWidth(width);
  ImGui::SliderFloat("UI scale", &s.ui_scale, 0.75F, 2.5F, "%.2f",
                     ImGuiSliderFlags_AlwaysClamp);
  tooltip("Size of text and widgets, on top of the display's scale");
  if (ImGui::Button("Reset camera")) {
    r.reset_camera = true;
  }
  tooltip("Default view of the domain (C)");
  ImGui::SameLine();
  if (ImGui::Button("Presentation")) {
    toggle_presentation(s);
  }
  tooltip("Hide the panels, show a large summary overlay (Tab or P)");
  ImGui::SameLine();
  if (ImGui::Button("Fullscreen")) {
    r.toggle_fullscreen = true;
  }
  tooltip("Toggle fullscreen (F11)");
}

void section_device(const UiView& v, VkPresentModeKHR& requested_mode) {
  text(v.ctx->device_name());
  muted_wrapped(v.ctx->driver_info());
  const uint32_t errors = v.ctx->validation_error_count();
  colored(errors == 0 ? kMutedColor : kErrorColor,
          std::format("Validation {}, {} errors",
                      v.ctx->validation_enabled() ? "on" : "off", errors));
  tooltip("Vulkan validation layers (on in debug builds)");
  text(std::format("Float atomics (S-atom): {}",
                   v.ctx->float32_atomic_add() ? "yes" : "no"));
  text(std::format(
      "Simulation buffers: {:.1f} MiB",
      static_cast<double>(v.sim->gpu_memory_bytes()) / (1024.0 * 1024.0)));
  tooltip("GPU memory allocated for particles, grids and bins");
  const VkExtent2D e = v.swapchain->extent();
  text(std::format("Swapchain {}x{}, {} images", e.width, e.height,
                   v.swapchain->image_count()));
  ImGui::SetNextItemWidth(-ImGui::GetFontSize() * 7.5F);
  if (ImGui::BeginCombo("Present mode", present_mode_name(requested_mode))) {
    for (const VkPresentModeKHR mode : v.swapchain->supported_present_modes()) {
      if (ImGui::Selectable(present_mode_name(mode), mode == requested_mode)) {
        requested_mode = mode;
      }
    }
    ImGui::EndCombo();
  }
  tooltip("FIFO = vsync; MAILBOX / IMMEDIATE = unthrottled frame rate");
}

// Returns the panel's right edge (screen x), so the badges centre on the
// rest of the window.
float build_panel(const UiView& v, UiState& s, UiRequests& r,
                  VkPresentModeKHR& requested_mode) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  const float margin = em * 0.6F;
  // Docked to the left edge at full height; laid out again whenever the
  // window or the UI scale changes (in between, the user may resize it).
  const bool relayout = vp->WorkSize.x != s.layout_width ||
                        vp->WorkSize.y != s.layout_height || em != s.layout_em;
  s.layout_width = vp->WorkSize.x;
  s.layout_height = vp->WorkSize.y;
  s.layout_em = em;
  const ImGuiCond cond = relayout ? ImGuiCond_Always : ImGuiCond_Appearing;
  ImGui::SetNextWindowPos(
      ImVec2(vp->WorkPos.x + margin, vp->WorkPos.y + margin), cond);
  ImGui::SetNextWindowSize(
      ImVec2(std::min(em * kPanelWidthEm, vp->WorkSize.x - (2.0F * margin)),
             vp->WorkSize.y - (2.0F * margin)),
      cond);
  ImGui::SetNextWindowBgAlpha(kPanelAlpha);
  if (!ImGui::Begin("CK-MPM vs MLS-MPM", nullptr,
                    ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return vp->WorkPos.x;
  }
  const float right = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x;
  section_status(v, s, r);
  if (ImGui::CollapsingHeader("Scene and method",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    section_setup(v, s, r);
  }
  if (ImGui::CollapsingHeader("Material and time step")) {
    section_material(v, s, r);
  }
  if (ImGui::CollapsingHeader("Q vs CK, this session",
                              ImGuiTreeNodeFlags_DefaultOpen)) {
    section_compare(v, r);
  }
  if (ImGui::CollapsingHeader("Performance", ImGuiTreeNodeFlags_DefaultOpen)) {
    section_performance(v, s);
  }
  if (ImGui::CollapsingHeader("View")) {
    section_view(s, r);
  }
  if (ImGui::CollapsingHeader("Device")) {
    section_device(v, requested_mode);
  }
  ImGui::Separator();
  if (ImGui::SmallButton("Keys and mouse (F1)")) {
    s.show_help = !s.show_help;
  }
  tooltip("Show every shortcut");
  ImGui::End();
  return right;
}

// --- overlays
// ------------------------------------------------------------------

constexpr ImGuiWindowFlags kOverlayFlags =
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
    ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoInputs;

// Places the next window at a fraction (0, 0.5 or 1) of the work area, pivot
// likewise, `margin` in from the edges it touches.
void place(float fx, float fy, float px, float py, float margin) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float x =
      vp->WorkPos.x + (fx * vp->WorkSize.x) + (margin * (1.0F - (2.0F * fx)));
  const float y =
      vp->WorkPos.y + (fy * vp->WorkSize.y) + (margin * (1.0F - (2.0F * fy)));
  ImGui::SetNextWindowPos(ImVec2(x, y), ImGuiCond_Always, ImVec2(px, py));
}

void presentation_overlay(const UiView& v, const UiState& s) {
  const float em = ImGui::GetFontSize();
  place(0.0F, 0.0F, 0.0F, 0.0F, em);
  ImGui::SetNextWindowBgAlpha(0.55F);
  if (ImGui::Begin("##presentation", nullptr, kOverlayFlags)) {
    push_overlay_wrap(36.0F);
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.5F);
    colored(kernel_color(v.active->kernel), kernel_long(v.active->kernel));
    ImGui::PopFont();
    text(std::format("{}  |  {}^3 grid  |  {} particles  |  P2G {}",
                     v.active->scene, v.active->cells,
                     grouped(v.sim->num_particles()),
                     strategy_label(v.active->strategy)));
    const double cpu_ms = v.stats->cpu_avg_ms();
    std::string line =
        std::format("{:.0f} fps", cpu_ms > 0.0 ? 1000.0 / cpu_ms : 0.0);
    if (v.stats->sim_frames() > 0) {
      line = std::format("GPU {:.3f} ms/substep  |  ",
                         v.stats->sim_ms_per_substep()) +
             line;
    }
    text(line + std::format("  |  t = {:.2f} s", v.sim->time()));
    const TimingEntry* self = v.log->find(*v.active);
    const TimingEntry* other = v.log->counterpart(*v.active);
    if (self != nullptr && other != nullptr &&
        self->frames >= kMinCompareFrames &&
        other->frames >= kMinCompareFrames) {
      const TimingEntry& q =
          v.active->kernel == Kernel::Quadratic ? *self : *other;
      const TimingEntry& ck =
          v.active->kernel == Kernel::Compact ? *self : *other;
      colored(kCkColor, std::format("CK / Q = {:.2f}x GPU time per substep",
                                    ck.mean_ms() / q.mean_ms()));
    }
    ImGui::PopTextWrapPos();
  }
  ImGui::End();

  place(1.0F, 1.0F, 1.0F, 1.0F, em * 0.5F);
  ImGui::SetNextWindowBgAlpha(0.0F);
  if (ImGui::Begin("##hint", nullptr, kOverlayFlags)) {
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7F, 0.7F, 0.75F, 0.55F));
    ImGui::TextUnformatted(s.show_help ? "" : "Tab: panels   F1: help");
    ImGui::PopStyleColor();
  }
  ImGui::End();
}

// PAUSED badge and toast, centred on the window right of `left` (screen x).
void status_badges(const UiState& s, float left) {
  const float em = ImGui::GetFontSize();
  const bool toast = !s.toast.empty() && ImGui::GetTime() < s.toast_until;
  if (!s.paused && !toast) {
    return;
  }
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float right = vp->WorkPos.x + vp->WorkSize.x;
  ImGui::SetNextWindowPos(ImVec2((left + right) * 0.5F, vp->WorkPos.y + em),
                          ImGuiCond_Always, ImVec2(0.5F, 0.0F));
  ImGui::SetNextWindowBgAlpha(0.65F);
  if (ImGui::Begin("##badges", nullptr, kOverlayFlags)) {
    // At most 30 font heights, and never wider than the free space.
    push_overlay_wrap(std::clamp(((right - left) / em) - 3.0F, 10.0F, 30.0F));
    if (s.paused) {
      ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3F);
      colored(kRestartColor, "PAUSED");
      ImGui::PopFont();
      ImGui::SameLine();
      colored(kMutedColor, "Space: play   .: step");
    }
    if (toast) {
      colored(s.toast_error ? kErrorColor : ImVec4(1.0F, 1.0F, 1.0F, 1.0F),
              s.toast);
    }
    ImGui::PopTextWrapPos();
  }
  ImGui::End();
}

void help_window(UiState& s) {
  if (!s.show_help) {
    return;
  }
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(ImVec2(vp->WorkPos.x + (vp->WorkSize.x * 0.5F),
                                 vp->WorkPos.y + (vp->WorkSize.y * 0.5F)),
                          ImGuiCond_Appearing, ImVec2(0.5F, 0.5F));
  if (!ImGui::Begin(
          "Keys and mouse", &s.show_help,
          ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoCollapse)) {
    ImGui::End();
    return;
  }
  constexpr std::array<std::pair<const char*, const char*>, 18> kKeys{{
      {"Left-drag", "orbit the camera"},
      {"Wheel, + / -", "zoom"},
      {"Arrow keys", "orbit the camera"},
      {"C", "reset the camera"},
      {"A", "auto-rotate on / off"},
      {"Space", "play / pause"},
      {". or N", "step one frame (pauses)"},
      {"R", "restart the scene"},
      {"[ / ]", "fewer / more substeps per frame"},
      {"K", "switch kernel Q <-> CK (restarts)"},
      {"1 - 8", "pick a scene (restarts)"},
      {"Tab or P", "presentation mode (hide panels)"},
      {"F11 or F", "fullscreen"},
      {"F1 or H", "this help"},
      {"Esc", "close help, leave presentation mode"},
      {"Hover", "any control shows what it does"},
      {"Ctrl-click", "type an exact value into a slider"},
      {"Double-click", "type into a drag field"},
  }};
  push_overlay_wrap(30.0F);
  if (ImGui::BeginTable(
          "keys", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
    for (const auto& [key, what] : kKeys) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      colored(kQColor, key);
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(what);
    }
    ImGui::EndTable();
  }
  muted_wrapped("Keys work unless a text field is being edited.");
  ImGui::PopTextWrapPos();
  ImGui::End();
}

}  // namespace

void show_toast(UiState& state, std::string text, bool error) {
  state.toast = std::move(text);
  state.toast_error = error;
  state.toast_until = ImGui::GetTime() + kToastSeconds;
}

void handle_shortcuts(UiState& state, UiRequests& requests) {
  const ImGuiIO& io = ImGui::GetIO();
  if (io.WantTextInput) {
    return;
  }
  const auto pressed = [](ImGuiKey key) {
    return ImGui::IsKeyPressed(key, false);
  };
  if (pressed(ImGuiKey_Space)) {
    toggle_pause(state);
  }
  if (pressed(ImGuiKey_Period) || pressed(ImGuiKey_N)) {
    step_once(state, requests);
  }
  if (pressed(ImGuiKey_R)) {
    requests.restart = true;
  }
  if (pressed(ImGuiKey_K)) {
    request_setup(state, requests,
                  with_kernel(state.setup, state.setup.kernel == Kernel::Compact
                                               ? Kernel::Quadratic
                                               : Kernel::Compact));
  }
  const auto scenes = scene_names();
  for (std::size_t i = 0; i < scenes.size() && i < 9; ++i) {
    const auto key = static_cast<ImGuiKey>(ImGuiKey_1 + static_cast<int>(i));
    if (pressed(key)) {
      SimSetup next = state.setup;
      next.scene = std::string(scenes[i]);
      request_setup(state, requests, next);
    }
  }
  if (pressed(ImGuiKey_C)) {
    requests.reset_camera = true;
  }
  if (pressed(ImGuiKey_A)) {
    state.auto_rotate = !state.auto_rotate;
    show_toast(state, state.auto_rotate ? "Auto-rotate on" : "Auto-rotate off");
  }
  if (pressed(ImGuiKey_Tab) || pressed(ImGuiKey_P)) {
    toggle_presentation(state);
  }
  if (pressed(ImGuiKey_F1) || pressed(ImGuiKey_H)) {
    state.show_help = !state.show_help;
  }
  if (pressed(ImGuiKey_F11) || pressed(ImGuiKey_F)) {
    requests.toggle_fullscreen = true;
  }
  if (pressed(ImGuiKey_Escape)) {
    if (state.show_help) {
      state.show_help = false;
    } else if (state.presentation) {
      toggle_presentation(state);
    }
  }
  if (ImGui::IsKeyPressed(ImGuiKey_LeftBracket) && state.substeps > 1) {
    --state.substeps;
    show_toast(state, std::format("{} substeps per frame", state.substeps));
  }
  if (ImGui::IsKeyPressed(ImGuiKey_RightBracket) &&
      state.substeps < kMaxSubstepsPerFrame) {
    ++state.substeps;
    show_toast(state, std::format("{} substeps per frame", state.substeps));
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Equal) ||
      ImGui::IsKeyPressed(ImGuiKey_KeypadAdd)) {
    requests.zoom += 1.0F;
  }
  if (ImGui::IsKeyPressed(ImGuiKey_Minus) ||
      ImGui::IsKeyPressed(ImGuiKey_KeypadSubtract)) {
    requests.zoom -= 1.0F;
  }
  const float turn = kKeyOrbitSpeed * io.DeltaTime;
  if (ImGui::IsKeyDown(ImGuiKey_LeftArrow)) {
    requests.orbit_yaw -= turn;
  }
  if (ImGui::IsKeyDown(ImGuiKey_RightArrow)) {
    requests.orbit_yaw += turn;
  }
  if (ImGui::IsKeyDown(ImGuiKey_UpArrow)) {
    requests.orbit_pitch += turn;
  }
  if (ImGui::IsKeyDown(ImGuiKey_DownArrow)) {
    requests.orbit_pitch -= turn;
  }
}

void build_ui(const UiView& view, UiState& state, UiRequests& requests,
              VkPresentModeKHR& requested_mode) {
  float left = ImGui::GetMainViewport()->WorkPos.x;
  if (state.presentation) {
    presentation_overlay(view, state);
  } else {
    left = build_panel(view, state, requests, requested_mode);
  }
  status_badges(state, left);
  help_window(state);
}

}  // namespace ckmpm
