#pragma once

#include "gpu/timer.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ckmpm {

// One GPU timer scope name, accumulated over frames. Scopes with the same
// name in one frame (one per substep, or one per grid) are summed first, so
// last/avg/sum are per-frame totals; simulation scopes also keep the average
// per substep (the frame total divided by that frame's substeps).
struct GpuStat {
  std::string name;
  bool sim = false;  // a simulation pass (not "points" / "imgui")
  double last_ms = 0.0;
  double avg_ms = 0.0;  // exponential moving average of the frame totals
  double sum_ms = 0.0;
  uint64_t samples = 0;
  double avg_ms_per_substep = 0.0;  // moving average, simulation scopes only
};

// Throttled snapshot of FrameStats for text/bars (refreshed ~every 0.5 s so
// numeric labels do not jitter while the plot tracks every frame).
struct DisplayGpuStat {
  std::string name;
  bool sim = false;
  double avg_ms = 0.0;
  double avg_ms_per_substep = 0.0;
};

struct DisplaySnapshot {
  bool valid = false;
  double cpu_avg_ms = 0.0;
  double sim_ms_per_substep = 0.0;
  uint64_t sim_frames = 0;
  std::vector<DisplayGpuStat> gpu;
};

// True for the viewer's rendering scopes ("points", "imgui"); every other
// scope is a simulation pass.
bool is_render_scope(std::string_view name);

// Viewer statistics: CPU frame interval and GPU scope timings, all as
// exponential moving averages (weight kSmoothing for the newest sample) plus
// plain means for the --frames summary, and a short history of the
// simulation GPU time per substep for the panel's plot.
class FrameStats {
 public:
  static constexpr double kSmoothing = 0.05;
  static constexpr std::size_t kHistory = 240;

  void add_cpu_frame(double ms);
  // One frame's scopes; `substeps` is how many substeps that frame recorded
  // (0 when paused: then only the render scopes are present).
  void add_gpu(const std::vector<TimedScope>& frame_scopes, uint32_t substeps);
  // Latches `display()` immediately on the first simulation sample / scope
  // change, and otherwise only once per `interval_s` seconds.
  void update_display(double now_s, double interval_s = 0.5);
  // Forgets everything (after the simulation is rebuilt: other passes).
  void reset() { *this = FrameStats{}; }

  [[nodiscard]] double cpu_avg_ms() const { return cpu_avg_ms_; }
  [[nodiscard]] double cpu_mean_ms() const {
    return cpu_samples_ == 0 ? 0.0
                             : cpu_sum_ms_ / static_cast<double>(cpu_samples_);
  }
  [[nodiscard]] const std::vector<GpuStat>& gpu() const { return gpu_; }
  [[nodiscard]] const DisplaySnapshot& display() const { return display_; }

  // Frames that ran simulation substeps since the last reset().
  [[nodiscard]] uint64_t sim_frames() const { return sim_frames_; }
  // The newest frame's simulation total / substeps, and its moving average.
  [[nodiscard]] double last_sim_ms_per_substep() const {
    return last_sim_ms_per_substep_;
  }
  [[nodiscard]] double sim_ms_per_substep() const {
    return avg_sim_ms_per_substep_;
  }
  // Ring buffer of the last kHistory per-substep samples, oldest at
  // history_offset() once full (ImGui::PlotLines' values_offset).
  [[nodiscard]] const std::array<float, kHistory>& history() const {
    return history_;
  }
  [[nodiscard]] std::size_t history_count() const { return history_count_; }
  [[nodiscard]] std::size_t history_offset() const {
    return history_count_ < kHistory ? 0 : history_next_;
  }

 private:
  double cpu_avg_ms_ = 0.0;
  double cpu_sum_ms_ = 0.0;
  uint64_t cpu_samples_ = 0;
  std::vector<GpuStat> gpu_;
  uint64_t sim_frames_ = 0;
  double last_sim_ms_per_substep_ = 0.0;
  double avg_sim_ms_per_substep_ = 0.0;
  std::array<float, kHistory> history_{};
  std::size_t history_next_ = 0;
  std::size_t history_count_ = 0;
  DisplaySnapshot display_;
  std::optional<double> last_display_time_;
};

}  // namespace ckmpm
