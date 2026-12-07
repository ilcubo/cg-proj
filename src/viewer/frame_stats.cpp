#include "viewer/frame_stats.hpp"

#include <algorithm>
#include <iterator>
#include <string_view>
#include <vector>

namespace ckmpm {

bool is_render_scope(std::string_view name) {
  return name == "points" || name == "imgui";
}

void FrameStats::add_cpu_frame(double ms) {
  cpu_avg_ms_ =
      cpu_samples_ == 0 ? ms : cpu_avg_ms_ + (kSmoothing * (ms - cpu_avg_ms_));
  cpu_sum_ms_ += ms;
  ++cpu_samples_;
}

void FrameStats::add_gpu(const std::vector<TimedScope>& frame_scopes,
                         uint32_t substeps) {
  std::vector<TimedScope> scopes;
  for (const auto& s : frame_scopes) {
    auto it = std::ranges::find(scopes, s.name, &TimedScope::name);
    if (it == scopes.end()) {
      scopes.push_back(s);
    } else {
      it->ms += s.ms;
    }
  }
  double sim_total = 0.0;
  bool any_sim = false;
  for (const auto& s : scopes) {
    auto it = std::ranges::find(gpu_, s.name, &GpuStat::name);
    const bool sim = !is_render_scope(s.name);
    const double per_substep =
        sim && substeps > 0 ? s.ms / static_cast<double>(substeps) : 0.0;
    if (it == gpu_.end()) {
      gpu_.push_back(GpuStat{.name = s.name,
                             .sim = sim,
                             .last_ms = s.ms,
                             .avg_ms = s.ms,
                             .sum_ms = 0.0,
                             .samples = 0,
                             .avg_ms_per_substep = per_substep});
      it = std::prev(gpu_.end());
    }
    GpuStat& stat = *it;
    stat.last_ms = s.ms;
    stat.avg_ms += kSmoothing * (s.ms - stat.avg_ms);
    stat.sum_ms += s.ms;
    ++stat.samples;
    if (sim && substeps > 0) {
      stat.avg_ms_per_substep +=
          kSmoothing * (per_substep - stat.avg_ms_per_substep);
      sim_total += s.ms;
      any_sim = true;
    }
  }
  if (!any_sim || substeps == 0) {
    return;
  }
  const double per_substep = sim_total / static_cast<double>(substeps);
  avg_sim_ms_per_substep_ =
      sim_frames_ == 0
          ? per_substep
          : avg_sim_ms_per_substep_ +
                (kSmoothing * (per_substep - avg_sim_ms_per_substep_));
  last_sim_ms_per_substep_ = per_substep;
  ++sim_frames_;
  history_[history_next_] = static_cast<float>(per_substep);
  history_next_ = (history_next_ + 1) % kHistory;
  history_count_ = std::min(history_count_ + 1, kHistory);
}

}  // namespace ckmpm
