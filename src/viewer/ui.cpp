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
constexpr ImVec4 kQFill{0.20F, 0.42F, 0.72F, 1.0F};
constexpr ImVec4 kCkFill{0.72F, 0.38F, 0.12F, 1.0F};
constexpr ImVec4 kLiveColor{0.45F, 0.85F, 0.50F, 1.0F};
constexpr ImVec4 kRestartColor{1.00F, 0.78F, 0.35F, 1.0F};
constexpr ImVec4 kErrorColor{1.00F, 0.42F, 0.42F, 1.0F};
constexpr ImVec4 kNeutralText{0.90F, 0.92F, 0.95F, 1.0F};
constexpr ImVec4 kMutedColor{0.62F, 0.66F, 0.72F, 1.0F};
constexpr ImVec4 kInactiveFill{0.15F, 0.17F, 0.21F, 1.0F};
constexpr double kToastSeconds = 2.8;
constexpr double kSceneConfirmSeconds = 3.0;
constexpr std::array<uint32_t, 6> kCellPresets{16, 32, 48, 64, 96, 128};
constexpr std::array<uint32_t, 5> kCoopWidths{8, 16, 32, 64, 128};
constexpr std::array<Strategy, 5> kStrategies{Strategy::GLink, Strategy::GCoop,
                                              Strategy::GCser, Strategy::SAtom,
                                              Strategy::SAtomFx};
constexpr float kKeyOrbitSpeed = 1.2F;
constexpr float kPanelWidthEm = 23.0F;
constexpr float kPanelAlpha = 0.90F;

ImVec4 kernel_color(Kernel kernel) {
  return kernel == Kernel::Compact ? kCkColor : kQColor;
}

const char* kernel_title(Kernel kernel) {
  return kernel == Kernel::Compact ? "CK-MPM" : "Quadratic MLS-MPM";
}

const char* kernel_subtitle(Kernel kernel) {
  return kernel == Kernel::Compact ? "compact kernel, 2 grids"
                                   : "B-spline, 1 grid";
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

void colored_line(const ImVec4& color, const std::string& s) {
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextUnformatted(s.c_str());
  ImGui::PopStyleColor();
}

void colored_wrapped(const ImVec4& color, const std::string& s) {
  ImGui::PushStyleColor(ImGuiCol_Text, color);
  ImGui::TextWrapped("%s", s.c_str());
  ImGui::PopStyleColor();
}

void muted_wrapped(const std::string& s) { colored_wrapped(kMutedColor, s); }

void tooltip(const char* s) { ImGui::SetItemTooltip("%s", s); }

void push_overlay_wrap(float em) {
  ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + (em * ImGui::GetFontSize()));
}

void right_aligned_text(const ImVec4& color, const std::string& s) {
  const float avail = ImGui::GetContentRegionAvail().x;
  const float text_w = ImGui::CalcTextSize(s.c_str()).x;
  if (avail > text_w) {
    ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (avail - text_w));
  }
  colored_line(color, s);
}

// Starts a 2-column form row: muted label on the left, widget fills the right.
bool begin_kv_table(const char* id, float label_em) {
  if (!ImGui::BeginTable(id, 2, ImGuiTableFlags_SizingFixedFit)) {
    return false;
  }
  ImGui::TableSetupColumn("label", ImGuiTableColumnFlags_WidthFixed,
                          ImGui::GetFontSize() * label_em);
  ImGui::TableSetupColumn("value", ImGuiTableColumnFlags_WidthStretch);
  return true;
}

void kv_label(const char* label) {
  ImGui::TableNextRow();
  ImGui::TableNextColumn();
  ImGui::AlignTextToFramePadding();
  colored_line(kMutedColor, label);
  ImGui::TableNextColumn();
}

void kv_text_row(const char* label, const std::string& value,
                 const ImVec4& value_color = kNeutralText) {
  ImGui::TableNextRow();
  ImGui::TableNextColumn();
  colored_line(kMutedColor, label);
  ImGui::TableNextColumn();
  right_aligned_text(value_color, value);
}

// Requests a rebuild with `next`. A new scene starts from its own material
// and bumps grid cells up to the scene's minimum if needed.
void request_setup(UiState& state, UiRequests& requests, SimSetup next) {
  if (next.scene != state.setup.scene) {
    next.cells = smallest_valid_cells_preset(next.scene, next.cells);
    state.live = scene_default_live(next.scene);
  }
  if (next == state.setup) {
    return;
  }
  state.setup = next;
  requests.setup = next;
}

void request_live(UiState& state, UiRequests& requests) {
  if (auto error = check_live(state.live)) {
    state.error = *error;
    state.error_detail = std::move(*error);
    return;
  }
  requests.live = state.live;
}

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

// --- shared Q vs CK comparison widget (panel footer + presentation overlay) --

void draw_compare_bar(const char* label, const ImVec4& color,
                      const std::optional<double>& ms, double max_ms,
                      float total_width) {
  const float em = ImGui::GetFontSize();
  const float row_h = std::max(ImGui::GetFrameHeight() * 0.78F, em * 1.18F);
  const float label_w = em * 1.85F;
  const float value_w = em * 4.5F;
  const float gap = em * 0.45F;
  const float bar_w =
      std::max(em * 2.0F, total_width - label_w - value_w - (2.0F * gap));

  const ImVec2 origin = ImGui::GetCursorScreenPos();
  ImDrawList* draw = ImGui::GetWindowDrawList();
  const float text_y = origin.y + ((row_h - em) * 0.5F);
  draw->AddText(ImVec2(origin.x, text_y), ImGui::GetColorU32(color), label);

  const float bar_x0 = origin.x + label_w + gap;
  const float bar_x1 = bar_x0 + bar_w;
  const float bar_pad = std::max(2.0F, row_h * 0.16F);
  const float bar_y0 = origin.y + bar_pad;
  const float bar_y1 = origin.y + row_h - bar_pad;
  draw->AddRectFilled(ImVec2(bar_x0, bar_y0), ImVec2(bar_x1, bar_y1),
                      IM_COL32(34, 39, 48, 220), 3.0F);
  if (ms && *ms > 0.0 && max_ms > 0.0) {
    const float frac =
        std::clamp(static_cast<float>(*ms / max_ms), 0.02F, 1.0F);
    draw->AddRectFilled(ImVec2(bar_x0, bar_y0),
                        ImVec2(bar_x0 + std::max(4.0F, bar_w * frac), bar_y1),
                        ImGui::GetColorU32(color), 3.0F);
  }

  const std::string val_text =
      ms ? format_ms_compact(*ms) : std::string("pending");
  const ImVec4 val_col = ms ? kNeutralText : kMutedColor;
  const float val_tw = ImGui::CalcTextSize(val_text.c_str()).x;
  draw->AddText(ImVec2(origin.x + total_width - val_tw, text_y),
                ImGui::GetColorU32(val_col), val_text.c_str());

  ImGui::Dummy(ImVec2(total_width, row_h));
}

ImVec4 verdict_color(CompareOutcome outcome) {
  switch (outcome) {
    case CompareOutcome::CkFaster:
      return kLiveColor;
    case CompareOutcome::CkSlower:
      return kRestartColor;
    case CompareOutcome::Tie:
      return kNeutralText;
  }
  return kNeutralText;
}

void draw_compare_widget(const UiView& v, float total_width) {
  const float base_font = ImGui::GetStyle().FontSizeBase;
  const TimingEntry* self = v.log->find(*v.active);
  const TimingEntry* other = v.log->counterpart(*v.active);

  const std::string header =
      std::format("Q vs CK \u00b7 {}, {}\u00b3, {}", v.active->scene,
                  v.active->cells, strategy_label(v.active->strategy));
  ImGui::PushFont(nullptr, base_font * 0.86F);
  colored_line(kMutedColor, header);
  ImGui::PopFont();

  std::optional<double> q_ms;
  std::optional<double> ck_ms;
  uint64_t q_frames = 0;
  uint64_t ck_frames = 0;

  if (self != nullptr) {
    if (v.active->kernel == Kernel::Quadratic) {
      q_ms = self->mean_ms();
      q_frames = self->frames;
    } else {
      ck_ms = self->mean_ms();
      ck_frames = self->frames;
    }
  } else if (v.stats->display().valid && v.stats->display().sim_frames > 0) {
    if (v.active->kernel == Kernel::Quadratic) {
      q_ms = v.stats->display().sim_ms_per_substep;
    } else {
      ck_ms = v.stats->display().sim_ms_per_substep;
    }
  }
  if (other != nullptr) {
    if (v.active->kernel == Kernel::Quadratic) {
      ck_ms = other->mean_ms();
      ck_frames = other->frames;
    } else {
      q_ms = other->mean_ms();
      q_frames = other->frames;
    }
  }

  const double max_ms = std::max(q_ms.value_or(0.0), ck_ms.value_or(0.0));
  ImGui::BeginGroup();
  draw_compare_bar("Q", kQColor, q_ms, max_ms, total_width);
  draw_compare_bar("CK", kCkColor, ck_ms, max_ms, total_width);
  ImGui::EndGroup();
  if (self != nullptr && other != nullptr) {
    ImGui::SetItemTooltip(
        "%s", std::format("Mean GPU ms/substep over {} Q and {} CK frames",
                          q_frames, ck_frames)
                  .c_str());
  } else {
    tooltip("Live GPU ms/substep on the same scene, grid and P2G strategy");
  }

  const bool both_ready = self != nullptr && other != nullptr &&
                          q_frames >= kMinCompareFrames &&
                          ck_frames >= kMinCompareFrames;
  if (both_ready) {
    const CompareVerdict v_res =
        compare_verdict(q_ms.value_or(0.0), ck_ms.value_or(0.0));
    ImGui::PushFont(nullptr, base_font * 1.12F);
    colored_line(verdict_color(v_res.outcome), v_res.sentence);
    ImGui::PopFont();
  } else if (self != nullptr && other != nullptr) {
    colored_line(
        kMutedColor,
        std::format("Measuring\u2026 Q {}/{}, CK {}/{} frames", q_frames,
                    kMinCompareFrames, ck_frames, kMinCompareFrames));
  } else {
    const Kernel target = v.active->kernel == Kernel::Compact
                              ? Kernel::Quadratic
                              : Kernel::Compact;
    colored_line(kMutedColor, std::format("Press K to compare with {}",
                                          kernel_short(target)));
  }

  ImGui::PushFont(nullptr, base_font * 0.84F);
  colored_line(kMutedColor,
               "Live, timers on \u00b7 bench & accuracy: docs/results/");
  ImGui::PopFont();
  tooltip(
      "Per-pass timestamps add overhead and viewer frames include rendering.\n"
      "Controlled benchmarks and accuracy (beam & impact): docs/results/");
}

float compare_widget_height() {
  const ImGuiStyle& st = ImGui::GetStyle();
  const float em = ImGui::GetFontSize();
  const float line_h = ImGui::GetTextLineHeight();
  const float row_h = std::max(ImGui::GetFrameHeight() * 0.78F, em * 1.18F);
  return (line_h * 0.86F) + st.ItemSpacing.y + (2.0F * row_h) +
         (2.0F * st.ItemSpacing.y) + (line_h * 1.12F) + st.ItemSpacing.y +
         (line_h * 0.84F);
}

// --- panel top: header, kernel toggle, setup form, playback ------------------

void draw_kernel_toggle(UiState& s, UiRequests& r,
                        const SimSetup& active_next) {
  SimSetup next = active_next;
  const float total_w = ImGui::GetContentRegionAvail().x;
  const float half_w = std::floor((total_w - 2.0F) * 0.5F);
  const float btn_h = ImGui::GetFrameHeight() * 1.15F;

  const auto segment = [&](const char* label, Kernel k, const ImVec4& fill,
                           const ImVec4& text_col, const char* tip) {
    const bool selected = next.kernel == k;
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0F);
    ImGui::PushStyleColor(ImGuiCol_Button, selected ? fill : kInactiveFill);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                          selected ? fill : ImVec4(0.22F, 0.25F, 0.31F, 1.0F));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, fill);
    ImGui::PushStyleColor(ImGuiCol_Text, selected ? kNeutralText : text_col);
    if (ImGui::Button(label, ImVec2(half_w, btn_h)) && !selected) {
      next = with_kernel(next, k);
    }
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
    tooltip(tip);
  };

  segment("Q  quadratic", Kernel::Quadratic, kQFill, kQColor,
          "Quadratic B-spline MLS-MPM: 1 grid, 27 nodes/particle (K)");
  ImGui::SameLine(0.0F, 2.0F);
  segment("CK  compact", Kernel::Compact, kCkFill, kCkColor,
          "CK-MPM: compact kernel, 2 staggered grids, 16 nodes/particle (K)");
  if (next != active_next) {
    request_setup(s, r, next);
  }
}

void draw_pinned_top(const UiView& v, UiState& s, UiRequests& r) {
  const float base_font = ImGui::GetStyle().FontSizeBase;
  const float em = ImGui::GetFontSize();

  ImGui::PushFont(nullptr, base_font * 1.24F);
  colored_line(kernel_color(v.active->kernel), kernel_title(v.active->kernel));
  ImGui::PopFont();
  ImGui::SameLine();
  ImGui::PushFont(nullptr, base_font * 0.86F);
  ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (em * 0.22F));
  colored_line(kMutedColor, kernel_subtitle(v.active->kernel));
  ImGui::PopFont();

  draw_kernel_toggle(s, r, s.setup);

  SimSetup next = s.setup;
  const uint32_t min_cells = scene_min_cells(next.scene);

  if (begin_kv_table("setup_kv", 5.5F)) {
    kv_label("Scene");
    ImGui::SetNextItemWidth(-1.0F);
    if (ImGui::BeginCombo("##scene", next.scene.c_str())) {
      int index = 1;
      for (const std::string_view name : scene_names()) {
        const std::string label = std::format("{}  ({})", name, index++);
        const bool selected = next.scene == name;
        if (ImGui::Selectable(label.c_str(), selected)) {
          next.scene = std::string(name);
        }
        ImGui::SetItemTooltip("%s",
                              std::string(scene_description(name)).c_str());
        if (selected) {
          ImGui::SetItemDefaultFocus();
        }
      }
      ImGui::EndCombo();
    }
    ImGui::SetItemTooltip(
        "%s\nShortcuts: keys 1\u20138 (rebuilds & resets material)",
        std::string(scene_description(next.scene)).c_str());

    kv_label("Grid");
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4.0F, 3.0F));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0F, 3.0F));
    for (std::size_t i = 0; i < kCellPresets.size(); ++i) {
      const uint32_t c = kCellPresets[i];
      if (i > 0) {
        ImGui::SameLine();
      }
      const bool supported = c >= min_cells;
      const bool active = next.cells == c;
      if (!supported) {
        ImGui::BeginDisabled();
      }
      if (active) {
        ImGui::PushStyleColor(
            ImGuiCol_Button, next.kernel == Kernel::Compact ? kCkFill : kQFill);
      }
      if (ImGui::SmallButton(std::format("{}", c).c_str())) {
        next.cells = c;
      }
      if (active) {
        ImGui::PopStyleColor();
      }
      if (!supported) {
        ImGui::EndDisabled();
      }
      if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        if (supported) {
          ImGui::SetTooltip("%u\u00b3 grid cells (\u0394x = %.4g m)", c,
                            1.0 / static_cast<double>(c));
        } else {
          ImGui::SetTooltip("%s needs at least %u\u00b3 cells",
                            next.scene.c_str(), min_cells);
        }
      }
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("\u2026")) {
      ImGui::OpenPopup("custom_cells_popup");
    }
    tooltip("Custom grid size (8\u2013256)");
    if (ImGui::BeginPopup("custom_cells_popup")) {
      static int popup_cells = 32;
      if (ImGui::IsWindowAppearing()) {
        popup_cells = static_cast<int>(next.cells);
      }
      ImGui::TextUnformatted("Grid cells per axis");
      ImGui::SetNextItemWidth(em * 8.0F);
      const bool enter = ImGui::InputInt("##custom_cells", &popup_cells, 8, 16,
                                         ImGuiInputTextFlags_EnterReturnsTrue);
      popup_cells = std::clamp(popup_cells, static_cast<int>(min_cells),
                               static_cast<int>(kMaxViewerCells));
      if (enter || ImGui::Button("Apply")) {
        next.cells = static_cast<uint32_t>(popup_cells);
        ImGui::CloseCurrentPopup();
      }
      ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);

    kv_label("P2G transfer");
    ImGui::SetNextItemWidth(-1.0F);
    if (ImGui::BeginCombo("##p2g", strategy_display(next.strategy))) {
      for (const Strategy st : kStrategies) {
        const bool supported =
            st != Strategy::SAtom || v.ctx->float32_atomic_add();
        const ImGuiSelectableFlags flags = supported
                                               ? ImGuiSelectableFlags_None
                                               : ImGuiSelectableFlags_Disabled;
        if (ImGui::Selectable(strategy_display(st), next.strategy == st,
                              flags)) {
          next.strategy = st;
        }
        if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
          ImGui::SetTooltip(
              "%s",
              supported
                  ? strategy_help(st)
                  : "Requires float atomic add (unsupported on this GPU)");
        }
      }
      ImGui::EndCombo();
    }
    tooltip(strategy_help(next.strategy));

    if (next.strategy == Strategy::GCoop) {
      kv_label("Group width");
      ImGui::SetNextItemWidth(-1.0F);
      const std::string current =
          std::format("{} threads/node", next.coop_width);
      if (ImGui::BeginCombo("##width", current.c_str())) {
        for (const uint32_t w : kCoopWidths) {
          const std::string label = w == default_coop_width(next.kernel)
                                        ? std::format("{}  ({} default)", w,
                                                      kernel_short(next.kernel))
                                        : std::format("{}", w);
          if (ImGui::Selectable(label.c_str(), next.coop_width == w)) {
            next.coop_width = w;
          }
        }
        ImGui::EndCombo();
      }
      tooltip("G-coop threads per grid node");
    }
    ImGui::EndTable();
  }
  request_setup(s, r, next);

  const Derived& d = v.sim->derived();
  const DisplaySnapshot& disp = v.stats->display();
  const double frame_ms = disp.valid ? disp.cpu_avg_ms : v.stats->cpu_avg_ms();
  const double speed_x =
      s.paused || frame_ms <= 0.0 ? 0.0 : s.substeps * d.dt * 1000.0 / frame_ms;

  if (begin_kv_table("status_kv", 5.5F)) {
    kv_text_row("Simulation",
                std::format("{} pts \u00b7 {}\u00b3",
                            grouped(v.sim->num_particles()), v.active->cells));
    kv_text_row("Progress",
                s.paused
                    ? std::format("Paused \u00b7 t = {:.2f} s", v.sim->time())
                    : std::format("t = {:.2f} s \u00b7 {:.2f}\u00d7 real time",
                                  v.sim->time(), speed_x),
                s.paused ? kRestartColor : kNeutralText);
    ImGui::EndTable();
  }

  if (v.ctx->validation_error_count() != 0) {
    colored_wrapped(kErrorColor,
                    std::format("{} Vulkan validation errors (see log)",
                                v.ctx->validation_error_count()));
  }
  if (!s.error.empty()) {
    colored_wrapped(kErrorColor, s.error);
    if (!s.error_detail.empty() && s.error_detail != s.error) {
      tooltip(s.error_detail.c_str());
    }
  }

  const float avail_w = ImGui::GetContentRegionAvail().x;
  const float gap = ImGui::GetStyle().ItemSpacing.x;
  const float btn_w = std::floor((avail_w - (2.0F * gap)) / 3.0F);
  const bool was_paused = s.paused;
  if (was_paused) {
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.55F, 0.38F, 0.12F, 1.0F));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                          ImVec4(0.66F, 0.46F, 0.16F, 1.0F));
  }
  if (ImGui::Button(was_paused ? "Play##play_pause" : "Pause##play_pause",
                    ImVec2(btn_w, 0.0F))) {
    toggle_pause(s);
  }
  if (was_paused) {
    ImGui::PopStyleColor(2);
  }
  tooltip("Run or freeze the simulation (Space)");
  ImGui::SameLine();
  if (ImGui::Button("Step", ImVec2(btn_w, 0.0F))) {
    step_once(s, r);
  }
  tooltip("Advance one frame of substeps while paused (. or N)");
  ImGui::SameLine();
  if (ImGui::Button("Restart", ImVec2(btn_w, 0.0F))) {
    r.restart = true;
  }
  tooltip("Reset particles to the initial state (R)");

  if (begin_kv_table("substeps_kv", 5.5F)) {
    kv_label("Substeps");
    int substeps = static_cast<int>(s.substeps);
    ImGui::SetNextItemWidth(-1.0F);
    if (ImGui::SliderInt("##substeps", &substeps, 1,
                         static_cast<int>(kMaxSubstepsPerFrame), "%d / frame",
                         ImGuiSliderFlags_AlwaysClamp)) {
      s.substeps = static_cast<uint32_t>(substeps);
    }
    tooltip("Substeps per rendered frame (spec default 8; [ and ] keys)");
    ImGui::EndTable();
  }
  ImGui::Separator();
}

// --- scrollable middle sections ----------------------------------------------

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
  bool changed = false;
  if (begin_kv_table("mat_kv", 6.2F)) {
    kv_label("Stiffness E");
    ImGui::SetNextItemWidth(-1.0F);
    changed |= slider_double("##E", &s.live.E, 1e3, 1e8, "%.3g Pa", true);
    tooltip("Young's modulus (higher = stiffer)");

    kv_label("Poisson \u03bd");
    ImGui::SetNextItemWidth(-1.0F);
    changed |= slider_double("##nu", &s.live.nu, 0.0, 0.49, "%.3f", false);
    tooltip("Poisson's ratio (0.5 is incompressible)");

    kv_label("Density \u03c1");
    ImGui::SetNextItemWidth(-1.0F);
    changed |= slider_double("##rho", &s.live.rho, 100.0, 20000.0,
                             "%.0f kg/m\u00b3", true);
    tooltip("Mass per volume (affects elastic wave speed and \u0394t)");

    kv_label("Gravity g");
    ImGui::SetNextItemWidth(-1.0F);
    changed |=
        ImGui::DragScalarN("##g", ImGuiDataType_Double, &s.live.gravity.x, 3,
                           0.05F, nullptr, nullptr, "%.2f");
    tooltip("Gravity x, y, z in m/s\u00b2 (double-click to type)");

    kv_label("");
    if (ImGui::SmallButton("Earth")) {
      s.live.gravity = {0.0, -9.81, 0.0};
      changed = true;
    }
    tooltip("g = (0, -9.81, 0) m/s\u00b2");
    ImGui::SameLine();
    if (ImGui::SmallButton("Zero-g")) {
      s.live.gravity = {0.0, 0.0, 0.0};
      changed = true;
    }
    tooltip("Zero gravity");

    bool fixed_dt = s.live.dt_override.has_value();
    kv_label(fixed_dt ? "Fixed \u0394t" : "CFL safety");
    if (ImGui::Checkbox("##fixed_dt", &fixed_dt)) {
      s.live.dt_override =
          fixed_dt ? std::optional<double>(v.sim->derived().dt) : std::nullopt;
      changed = true;
    }
    tooltip("Toggle fixed \u0394t vs CFL-derived \u0394t");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0F);
    if (s.live.dt_override) {
      double dt = *s.live.dt_override;
      if (slider_double("##dt", &dt, 1e-6, 1e-2, "%.3g s", true)) {
        s.live.dt_override = dt;
        changed = true;
      }
      tooltip("Substep time step \u0394t (too large destabilizes)");
    } else {
      changed |= slider_double("##cfl", &s.live.cfl, 0.05, 1.0, "%.2f", false);
      tooltip(
          "CFL safety factor: \u0394t = CFL \u00b7 \u0394x / c_p (<= 0.5 "
          "recommended)");
    }

    const Derived& d = v.sim->derived();
    const double wave =
        std::sqrt((d.lambda + (2.0 * d.mu)) / v.sim->params().rho);
    kv_text_row("Derived \u0394t", std::format("{:.3g} s", d.dt), kMutedColor);
    kv_text_row("Wave speed", std::format("{:.3g} m/s", wave), kMutedColor);
    ImGui::EndTable();
  }

  if (ImGui::SmallButton("Reset to scene defaults")) {
    s.live = scene_default_live(v.active->scene);
    changed = true;
  }
  tooltip("Restore default material, gravity and \u0394t for this scene");
  if (changed) {
    request_live(s, r);
  }
}

void pass_bars(const DisplaySnapshot& disp, Kernel kernel) {
  double max_ms = 0.0;
  for (const DisplayGpuStat& g : disp.gpu) {
    if (g.sim) {
      max_ms = std::max(max_ms, g.avg_ms_per_substep);
    }
  }
  if (max_ms <= 0.0) {
    return;
  }
  if (!ImGui::BeginTable("passes", 3, ImGuiTableFlags_SizingFixedFit)) {
    return;
  }
  const float em = ImGui::GetFontSize();
  ImGui::TableSetupColumn("pass", ImGuiTableColumnFlags_WidthFixed, em * 5.6F);
  ImGui::TableSetupColumn("bar", ImGuiTableColumnFlags_WidthStretch);
  ImGui::TableSetupColumn("time", ImGuiTableColumnFlags_WidthFixed, em * 4.4F);

  const ImVec4 bar_col = kernel_color(kernel);
  ImDrawList* draw = ImGui::GetWindowDrawList();
  for (const DisplayGpuStat& g : disp.gpu) {
    if (!g.sim) {
      continue;
    }
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    colored_line(kMutedColor, g.name);
    ImGui::TableNextColumn();
    const float w = std::max(em * 2.0F, ImGui::GetContentRegionAvail().x);
    const float h = ImGui::GetTextLineHeight();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const float pad = 2.0F;
    draw->AddRectFilled(ImVec2(p0.x, p0.y + pad),
                        ImVec2(p0.x + w, p0.y + h - pad),
                        IM_COL32(34, 39, 48, 220), 2.5F);
    const float frac = std::clamp(
        static_cast<float>(g.avg_ms_per_substep / max_ms), 0.02F, 1.0F);
    draw->AddRectFilled(ImVec2(p0.x, p0.y + pad),
                        ImVec2(p0.x + std::max(3.0F, w * frac), p0.y + h - pad),
                        ImGui::GetColorU32(bar_col), 2.5F);
    ImGui::Dummy(ImVec2(w, h));
    ImGui::TableNextColumn();
    right_aligned_text(kNeutralText, format_pass_time(g.avg_ms_per_substep));
  }
  ImGui::EndTable();
}

void section_performance(const UiView& v, const UiState& s) {
  const DisplaySnapshot& disp = v.stats->display();
  const double cpu_ms = disp.valid ? disp.cpu_avg_ms : v.stats->cpu_avg_ms();
  const double sim_ms =
      disp.valid ? disp.sim_ms_per_substep : v.stats->sim_ms_per_substep();
  const uint64_t sim_frames =
      disp.valid ? disp.sim_frames : v.stats->sim_frames();

  if (begin_kv_table("perf_kv", 7.2F)) {
    if (sim_frames > 0) {
      kv_text_row("Sim GPU / step", format_ms_compact(sim_ms),
                  kernel_color(v.active->kernel));
      kv_text_row("Sim GPU / frame", format_ms_compact(sim_ms * s.substeps));
    }
    kv_text_row("Frame interval", format_ms_compact(cpu_ms));
    for (const DisplayGpuStat& g : disp.gpu) {
      if (!g.sim) {
        kv_text_row(g.name == "points" ? "Render points" : "Render UI",
                    format_pass_time(g.avg_ms), kMutedColor);
      }
    }
    ImGui::EndTable();
  }

  if (sim_frames == 0) {
    muted_wrapped(s.paused ? "Paused: no simulation passes running."
                           : "Waiting for GPU pass timings\u2026");
  } else {
    const auto& h = v.stats->history();
    const auto count = static_cast<int>(v.stats->history_count());
    const float max_value = *std::max_element(h.begin(), h.begin() + count);
    ImGui::PlotLines("##history", h.data(), count,
                     static_cast<int>(v.stats->history_offset()),
                     "ms/substep (live)", 0.0F, max_value * 1.15F,
                     ImVec2(-1.0F, ImGui::GetFontSize() * 3.0F));
    tooltip("GPU time per substep over recent frames (0 at the bottom)");
    pass_bars(disp, v.active->kernel);
  }
  muted_wrapped("Numbers refresh every 0.5 s; pass timers add overhead.");
}

void section_session_log(const UiView& v, UiRequests& r) {
  if (v.log->entries().empty()) {
    muted_wrapped("No completed runs logged yet (10 warm-up frames first).");
    return;
  }
  const float em = ImGui::GetFontSize();
  const std::size_t shown_rows =
      std::min<std::size_t>(v.log->entries().size(), 5U);
  const float row_h = ImGui::GetTextLineHeightWithSpacing();
  const float table_h =
      (static_cast<float>(shown_rows + 1U) * row_h) + (em * 0.4F);

  if (ImGui::BeginTable("log", 3,
                        ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerH |
                            ImGuiTableFlags_ScrollY |
                            ImGuiTableFlags_SizingFixedFit,
                        ImVec2(-1.0F, table_h))) {
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Setup", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Scene", ImGuiTableColumnFlags_WidthFixed,
                            em * 5.6F);
    ImGui::TableSetupColumn("ms/step", ImGuiTableColumnFlags_WidthFixed,
                            em * 4.2F);
    ImGui::TableHeadersRow();
    for (const TimingEntry& e : v.log->entries()) {
      ImGui::TableNextRow();
      if (e.setup == *v.active) {
        ImGui::TableSetBgColor(
            ImGuiTableBgTarget_RowBg1,
            ImGui::GetColorU32(ImGuiCol_HeaderHovered, 0.55F));
      }
      ImGui::TableNextColumn();
      colored_line(kernel_color(e.setup.kernel), setup_label(e.setup));
      ImGui::TableNextColumn();
      colored_line(kNeutralText, e.setup.scene);
      ImGui::SetItemTooltip(
          "%s", std::format("{} particles", grouped(e.particles)).c_str());
      ImGui::TableNextColumn();
      right_aligned_text(kNeutralText, format_ms_compact(e.mean_ms()));
      ImGui::SetItemTooltip("%s",
                            std::format("Mean of {} frames", e.frames).c_str());
    }
    ImGui::EndTable();
  }
  if (ImGui::SmallButton("Clear log")) {
    r.clear_log = true;
  }
  tooltip("Clear measured session timings");
}

void section_view(UiState& s, UiRequests& r) {
  if (begin_kv_table("view_kv", 6.2F)) {
    kv_label("Point size");
    ImGui::SetNextItemWidth(-1.0F);
    ImGui::SliderFloat("##pt_sz", &s.point_pixels, 1.0F, 10.0F, "%.1f px",
                       ImGuiSliderFlags_AlwaysClamp);
    tooltip("On-screen diameter of each particle sphere");

    kv_label("Auto-rotate");
    ImGui::Checkbox("##auto_rot", &s.auto_rotate);
    tooltip("Orbit camera automatically (A)");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1.0F);
    ImGui::SliderFloat("##rot_spd", &s.rotate_speed, -1.0F, 1.0F, "%.2f rad/s");
    tooltip("Auto-rotate angular speed");

    kv_label("UI scale");
    ImGui::SetNextItemWidth(-1.0F);
    ImGui::SliderFloat("##ui_scale", &s.ui_scale, 0.75F, 2.5F, "%.2f\u00d7",
                       ImGuiSliderFlags_AlwaysClamp);
    tooltip("Scale text and widgets on top of display DPI");
    ImGui::EndTable();
  }
  if (ImGui::SmallButton("Reset camera")) {
    r.reset_camera = true;
  }
  tooltip("Default camera angle (C)");
  ImGui::SameLine();
  if (ImGui::SmallButton("Fullscreen")) {
    r.toggle_fullscreen = true;
  }
  tooltip("Toggle fullscreen (F11)");
}

void section_device(const UiView& v, VkPresentModeKHR& requested_mode) {
  const uint32_t errors = v.ctx->validation_error_count();
  const VkExtent2D e = v.swapchain->extent();
  if (begin_kv_table("dev_kv", 6.5F)) {
    kv_text_row("GPU", v.ctx->device_name());
    kv_text_row("Validation",
                std::format("{}, {} errors",
                            v.ctx->validation_enabled() ? "on" : "off", errors),
                errors == 0 ? kMutedColor : kErrorColor);
    kv_text_row("Float atomics", v.ctx->float32_atomic_add() ? "yes" : "no");
    kv_text_row("Sim buffers",
                std::format("{:.1f} MiB",
                            static_cast<double>(v.sim->gpu_memory_bytes()) /
                                (1024.0 * 1024.0)));
    kv_text_row("Swapchain", std::format("{}\u00d7{}, {} imgs", e.width,
                                         e.height, v.swapchain->image_count()));
    kv_label("Present mode");
    ImGui::SetNextItemWidth(-1.0F);
    if (ImGui::BeginCombo("##present", present_mode_name(requested_mode))) {
      for (const VkPresentModeKHR mode :
           v.swapchain->supported_present_modes()) {
        if (ImGui::Selectable(present_mode_name(mode),
                              mode == requested_mode)) {
          requested_mode = mode;
        }
      }
      ImGui::EndCombo();
    }
    tooltip("FIFO = vsync; MAILBOX / IMMEDIATE = unthrottled");
    ImGui::EndTable();
  }
  muted_wrapped(v.ctx->driver_info());
}

// --- docked left panel -------------------------------------------------------

float build_panel(const UiView& v, UiState& s, UiRequests& r,
                  VkPresentModeKHR& requested_mode) {
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float em = ImGui::GetFontSize();
  const float margin = em * 0.6F;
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
                    ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
                        ImGuiWindowFlags_NoScrollWithMouse)) {
    ImGui::End();
    return 0.0F;
  }

  const float right = ImGui::GetWindowPos().x + ImGui::GetWindowSize().x;
  const float panel_frac = std::clamp(
      (right - vp->WorkPos.x) / std::max(1.0F, vp->WorkSize.x), 0.0F, 0.45F);

  ImGui::BeginDisabled(v.rebuilding != nullptr);
  draw_pinned_top(v, s, r);

  const ImGuiStyle& st = ImGui::GetStyle();
  const float footer_h = st.ItemSpacing.y + 2.0F + compare_widget_height() +
                         st.ItemSpacing.y + ImGui::GetFrameHeight() + 2.0F;
  const float middle_h =
      std::max(em * 3.0F, ImGui::GetContentRegionAvail().y - footer_h);

  if (ImGui::BeginChild("##sections", ImVec2(0.0F, middle_h),
                        ImGuiChildFlags_None)) {
    if (ImGui::CollapsingHeader("Material & \u0394t  \u00b7  live")) {
      section_material(v, s, r);
    }
    if (ImGui::CollapsingHeader("Performance")) {
      section_performance(v, s);
    }
    const std::string log_title =
        std::format("Session log ({})###session_log", v.log->entries().size());
    if (ImGui::CollapsingHeader(log_title.c_str())) {
      section_session_log(v, r);
    }
    if (ImGui::CollapsingHeader("View")) {
      section_view(s, r);
    }
    if (ImGui::CollapsingHeader("Device")) {
      section_device(v, requested_mode);
    }
  }
  ImGui::EndChild();

  ImGui::Separator();
  draw_compare_widget(v, ImGui::GetContentRegionAvail().x);
  const float util_gap = st.ItemSpacing.x;
  const float util_w =
      std::floor((ImGui::GetContentRegionAvail().x - util_gap) * 0.5F);
  if (ImGui::Button("F1  Help", ImVec2(util_w, 0.0F))) {
    s.show_help = !s.show_help;
  }
  tooltip("Show keyboard and mouse shortcuts");
  ImGui::SameLine();
  if (ImGui::Button("Tab  Present", ImVec2(util_w, 0.0F))) {
    toggle_presentation(s);
  }
  tooltip("Hide panels and enlarge overlay for stage presentation");
  ImGui::EndDisabled();

  ImGui::End();
  return panel_frac;
}

// --- overlays ----------------------------------------------------------------

constexpr ImGuiWindowFlags kOverlayFlags =
    ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
    ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
    ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
    ImGuiWindowFlags_NoInputs;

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
  const float base_font = ImGui::GetStyle().FontSizeBase;
  const Derived& d = v.sim->derived();
  const DisplaySnapshot& disp = v.stats->display();
  const double frame_ms = disp.valid ? disp.cpu_avg_ms : v.stats->cpu_avg_ms();
  const double sim_ms =
      disp.valid ? disp.sim_ms_per_substep : v.stats->sim_ms_per_substep();
  const uint64_t sim_frames =
      disp.valid ? disp.sim_frames : v.stats->sim_frames();
  const double speed_x =
      s.paused || frame_ms <= 0.0 ? 0.0 : s.substeps * d.dt * 1000.0 / frame_ms;

  // Top-left: compact method badge + scene + GPU timing (no vsync-capped fps).
  place(0.0F, 0.0F, 0.0F, 0.0F, em * 0.85F);
  ImGui::SetNextWindowBgAlpha(0.62F);
  if (ImGui::Begin("##pres_header", nullptr, kOverlayFlags)) {
    ImGui::PushFont(nullptr, base_font * 1.32F);
    colored_line(kernel_color(v.active->kernel),
                 kernel_title(v.active->kernel));
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (em * 0.16F));
    colored_line(kMutedColor, kernel_subtitle(v.active->kernel));

    colored_line(kMutedColor,
                 std::format("{} \u00b7 {}\u00b3 \u00b7 {} particles \u00b7 {}",
                             v.active->scene, v.active->cells,
                             grouped(v.sim->num_particles()),
                             strategy_label(v.active->strategy)));

    const std::string gpu_str =
        sim_frames > 0 ? format_ms_compact(sim_ms) : std::string("measuring");
    colored_line(
        kNeutralText,
        std::format(
            "GPU {}/substep \u00b7 {:.2f}\u00d7 real time \u00b7 t = {:.2f} s",
            gpu_str, speed_x, v.sim->time()));
  }
  ImGui::End();

  // Bottom-left: same Q vs CK comparison widget as the panel.
  place(0.0F, 1.0F, 0.0F, 1.0F, em * 0.85F);
  ImGui::SetNextWindowBgAlpha(0.62F);
  if (ImGui::Begin("##pres_compare", nullptr, kOverlayFlags)) {
    draw_compare_widget(v, em * 21.5F);
  }
  ImGui::End();

  // Bottom-right: subtle key reminder (hidden while help is open).
  if (!s.show_help) {
    place(1.0F, 1.0F, 1.0F, 1.0F, em * 0.6F);
    ImGui::SetNextWindowBgAlpha(0.0F);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0F);
    if (ImGui::Begin("##hint", nullptr, kOverlayFlags)) {
      ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.75F, 0.78F, 0.84F, 0.65F));
      ImGui::TextUnformatted("Tab: panels  \u00b7  F1: help");
      ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleVar();
  }
}

void status_badges(const UiState& s, float left_x) {
  const float em = ImGui::GetFontSize();
  const bool toast = !s.toast.empty() && ImGui::GetTime() < s.toast_until;
  if (!s.paused && !toast) {
    return;
  }
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float right = vp->WorkPos.x + vp->WorkSize.x;
  ImGui::SetNextWindowPos(ImVec2((left_x + right) * 0.5F, vp->WorkPos.y + em),
                          ImGuiCond_Always, ImVec2(0.5F, 0.0F));
  ImGui::SetNextWindowBgAlpha(0.72F);
  if (ImGui::Begin("##badges", nullptr, kOverlayFlags)) {
    push_overlay_wrap(std::clamp(((right - left_x) / em) - 3.0F, 10.0F, 30.0F));
    if (s.paused) {
      ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.25F);
      colored_line(kRestartColor, "PAUSED");
      ImGui::PopFont();
      ImGui::SameLine();
      colored_line(kMutedColor, "Space: play  \u00b7  .: step");
    }
    if (toast) {
      colored_wrapped(s.toast_error ? kErrorColor : kNeutralText, s.toast);
    }
    ImGui::PopTextWrapPos();
  }
  ImGui::End();
}

void rebuild_scrim(const SimSetup* rebuilding) {
  if (rebuilding == nullptr) {
    return;
  }
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  ImDrawList* fg = ImGui::GetForegroundDrawList();
  const ImVec2 p0 = vp->Pos;
  const ImVec2 p1(vp->Pos.x + vp->Size.x, vp->Pos.y + vp->Size.y);
  fg->AddRectFilled(p0, p1, IM_COL32(10, 12, 16, 145));

  const float em = ImGui::GetFontSize();
  const std::string title =
      std::format("Rebuilding {} \u00b7 {} \u00b7 {}\u00b3\u2026",
                  kernel_short(rebuilding->kernel),
                  strategy_label(rebuilding->strategy), rebuilding->cells);
  const std::string sub = std::format("Scene: {}", rebuilding->scene);
  const ImVec2 t_sz = ImGui::CalcTextSize(title.c_str());
  const ImVec2 s_sz = ImGui::CalcTextSize(sub.c_str());
  const float box_w = std::max(t_sz.x, s_sz.x) + (em * 2.4F);
  const float box_h = (em * 3.4F);
  const ImVec2 c(vp->WorkPos.x + (vp->WorkSize.x * 0.5F),
                 vp->WorkPos.y + (vp->WorkSize.y * 0.5F));
  const ImVec2 r0(c.x - (box_w * 0.5F), c.y - (box_h * 0.5F));
  const ImVec2 r1(c.x + (box_w * 0.5F), c.y + (box_h * 0.5F));
  fg->AddRectFilled(r0, r1, IM_COL32(22, 25, 32, 245), 8.0F);
  fg->AddRect(r0, r1, ImGui::GetColorU32(kernel_color(rebuilding->kernel)),
              8.0F, 0, 1.5F);
  fg->AddText(ImVec2(c.x - (t_sz.x * 0.5F), r0.y + (em * 0.7F)),
              ImGui::GetColorU32(kNeutralText), title.c_str());
  fg->AddText(ImVec2(c.x - (s_sz.x * 0.5F), r0.y + (em * 1.9F)),
              ImGui::GetColorU32(kMutedColor), sub.c_str());
}

void help_window(UiState& s) {
  if (!s.show_help) {
    return;
  }
  const float em = ImGui::GetFontSize();
  // Anchored on the right so it never overlaps the panel or presentation
  // header.
  place(1.0F, 0.5F, 1.0F, 0.5F, em);
  if (!ImGui::Begin("Keys and mouse", &s.show_help,
                    ImGuiWindowFlags_AlwaysAutoResize |
                        ImGuiWindowFlags_NoCollapse |
                        ImGuiWindowFlags_NoSavedSettings)) {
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
      {"1 \u2013 8", "pick scene (2\u00d7 tap if custom material)"},
      {"Tab or P", "presentation mode (hide panels)"},
      {"F11 or F", "fullscreen"},
      {"F1 or H", "this help"},
      {"Esc", "close help, leave presentation mode"},
      {"Hover", "any control explains what it does"},
      {"Ctrl-click", "type an exact value into a slider"},
      {"Double-click", "type into a drag field"},
  }};
  push_overlay_wrap(28.0F);
  if (ImGui::BeginTable(
          "keys", 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_RowBg)) {
    for (const auto& [key, what] : kKeys) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      colored_line(kQColor, key);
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
      const std::string target_scene(scenes[i]);
      if (target_scene == state.setup.scene) {
        continue;
      }
      const bool customized =
          is_material_customized(state.setup.scene, state.live);
      if (!customized || (state.pending_scene_key == target_scene &&
                          ImGui::GetTime() < state.pending_scene_until)) {
        state.pending_scene_key.clear();
        SimSetup next = state.setup;
        next.scene = target_scene;
        const uint32_t raised =
            smallest_valid_cells_preset(target_scene, next.cells);
        const bool grid_bumped = raised != next.cells;
        request_setup(state, requests, next);
        if (customized) {
          show_toast(state,
                     std::format("Scene: {} \u2014 material reset to defaults",
                                 target_scene));
        } else if (grid_bumped) {
          show_toast(state, std::format("Scene: {} (grid raised to {}\u00b3)",
                                        target_scene, raised));
        }
      } else {
        state.pending_scene_key = target_scene;
        state.pending_scene_until = ImGui::GetTime() + kSceneConfirmSeconds;
        show_toast(state, std::format("Custom material active \u2014 press {} "
                                      "again to switch to {} (resets material)",
                                      i + 1U, target_scene));
      }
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
  if (state.presentation) {
    state.panel_right_frac = 0.0F;
    presentation_overlay(view, state);
  } else {
    state.panel_right_frac = build_panel(view, state, requests, requested_mode);
  }
  const ImGuiViewport* vp = ImGui::GetMainViewport();
  const float free_left =
      vp->WorkPos.x + (state.panel_right_frac * vp->WorkSize.x);
  status_badges(state, free_left);
  help_window(state);
  rebuild_scrim(view.rebuilding);
}

}  // namespace ckmpm
