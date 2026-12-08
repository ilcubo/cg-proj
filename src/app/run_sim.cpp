#include "app/run_sim.hpp"

#include "gpu/context.hpp"
#include "gpu/renderdoc.hpp"
#include "gpu/timer.hpp"
#include "gpu/vk_check.hpp"
#include "sim/cpu_reference.hpp"
#include "sim/gpu_simulator.hpp"
#include "sim/metrics.hpp"
#include "sim/scene.hpp"
#include "sim/snapshot.hpp"
#include "sim/strategy_select.hpp"
#include "viewer/frame_recorder.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ckmpm {

namespace {

// Substeps per recorded command buffer.
constexpr uint32_t kBatch = 16;
constexpr std::string_view kBatchScope = "batch";

#ifdef _WIN32
constexpr std::string_view kOs = "windows";
#else
#ifdef __linux__
constexpr std::string_view kOs = "linux";
#else
constexpr std::string_view kOs = "other";
#endif
#endif

std::string_view kernel_name(Kernel k) {
  return k == Kernel::Compact ? "ck" : "q";
}

std::string_view strategy_name(Strategy s) {
  switch (s) {
    case Strategy::GCoop:
      return "gcoop";
    case Strategy::SAtom:
      return "satom";
    case Strategy::GCser:
      return "gcser";
    case Strategy::SAtomFx:
      return "satomfx";
    case Strategy::GLink:
      break;
  }
  return "glink";
}

// "gcoop (width 16)" for G-coop, else the strategy name.
std::string strategy_label(Strategy s, uint32_t coop_width) {
  if (s == Strategy::GCoop) {
    return std::format("gcoop (width {})", coop_width);
  }
  return std::string(strategy_name(s));
}

// A selector candidate: strategy_label, plus merged/direct for S-atom-fx.
std::string choice_label(const StrategyChoice& c) {
  if (c.strategy == Strategy::SAtomFx) {
    return std::format("satomfx ({})", c.fx_subgroup ? "merged" : "direct");
  }
  return strategy_label(c.strategy, c.coop_width);
}

std::string json_string(std::string_view s) {
  std::string out = "\"";
  for (const char c : s) {
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if (static_cast<unsigned char>(c) < 0x20) {
      out += std::format("\\u{:04x}", static_cast<unsigned>(c));
    } else {
      out += c;
    }
  }
  return out + "\"";
}

// GPU milliseconds per timer scope name, summed over every resolve, in first-
// seen order.
struct PassTotals {
  std::vector<std::pair<std::string, double>> totals;

  void add(const std::vector<TimedScope>& scopes) {
    for (const auto& scope : scopes) {
      auto it = std::ranges::find(totals, scope.name,
                                  &std::pair<std::string, double>::first);
      if (it == totals.end()) {
        totals.emplace_back(scope.name, scope.ms);
      } else {
        it->second += scope.ms;
      }
    }
  }
  [[nodiscard]] double get(std::string_view name) const {
    const auto it =
        std::ranges::find(totals, name, &std::pair<std::string, double>::first);
    return it == totals.end() ? 0.0 : it->second;
  }
};

// A command buffer holding `substeps` substeps, recorded once, plus its
// timer. Always times the whole batch; with `pass_timers` also every pass
// (which puts timestamp writes between the passes).
class RecordedBatch {
 public:
  RecordedBatch(GpuContext& ctx, VkCommandPool pool, const GpuSimulator& sim,
                uint32_t substeps, bool pass_timers)
      : substeps_(substeps),
        timer_(ctx, (substeps * GpuSimulator::kMaxScopesPerSubstep) + 1) {
    VkCommandBufferAllocateInfo info{};
    info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    info.commandPool = pool;
    info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    info.commandBufferCount = 1;
    vk_check(vkAllocateCommandBuffers(ctx.device(), &info, &cmd_),
             "vkAllocateCommandBuffers");
    VkCommandBufferBeginInfo begin{};
    begin.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    vk_check(vkBeginCommandBuffer(cmd_, &begin), "vkBeginCommandBuffer");
    timer_.reset(cmd_);
    const uint32_t scope = timer_.begin(cmd_, kBatchScope);
    sim.record(cmd_, pass_timers ? &timer_ : nullptr, substeps);
    timer_.end(cmd_, scope);
    vk_check(vkEndCommandBuffer(cmd_), "vkEndCommandBuffer");
  }

  // Submits, waits on `fence`, and adds the timings to `totals`.
  void run(GpuContext& ctx, VkFence fence, PassTotals& totals) {
    VkCommandBufferSubmitInfo cmd_info{};
    cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmd_info.commandBuffer = cmd_;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cmd_info;
    vk_check(vkResetFences(ctx.device(), 1, &fence), "vkResetFences");
    vk_check(vkQueueSubmit2(ctx.queue(), 1, &submit, fence), "vkQueueSubmit2");
    vk_check(vkWaitForFences(ctx.device(), 1, &fence, VK_TRUE, UINT64_MAX),
             "vkWaitForFences");
    totals.add(timer_.resolve());
  }

  [[nodiscard]] uint32_t substeps() const { return substeps_; }

 private:
  uint32_t substeps_;
  GpuTimer timer_;
  VkCommandBuffer cmd_ = VK_NULL_HANDLE;
};

struct PoolAndFence {
  VkDevice device;
  VkCommandPool pool = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;

  explicit PoolAndFence(GpuContext& ctx) : device(ctx.device()) {
    VkCommandPoolCreateInfo pool_info{};
    pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pool_info.queueFamilyIndex = ctx.queue_family();
    vk_check(vkCreateCommandPool(device, &pool_info, nullptr, &pool),
             "vkCreateCommandPool");
    VkFenceCreateInfo fence_info{};
    fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    vk_check(vkCreateFence(device, &fence_info, nullptr, &fence),
             "vkCreateFence");
  }
  ~PoolAndFence() {
    vkDestroyFence(device, fence, nullptr);
    vkDestroyCommandPool(device, pool, nullptr);
  }
  PoolAndFence(const PoolAndFence&) = delete;
  PoolAndFence& operator=(const PoolAndFence&) = delete;
};

void write_bench(const std::filesystem::path& path, const GpuContext& gpu,
                 const Options& options, const GpuSimulator& sim,
                 const PassTotals& totals, double ms_per_substep,
                 double wall_ms, const StrategySelection* selection) {
  std::string passes;
  for (const auto& [name, ms] : totals.totals) {
    if (name == kBatchScope) {
      continue;
    }
    passes += std::format(
        R"({}{}: {{"total_ms": {:.6f}, "per_substep_ms": {:.6f}}})",
        passes.empty() ? "" : ", ", json_string(name), ms, ms / options.steps);
  }
  // --strategy select: what the selector timed and what it cost.
  // S-atom-fx settings; null for every other strategy.
  std::string fx_scale_json = "null";
  std::string fx_subgroup_json = "null";
  if (sim.params().strategy == Strategy::SAtomFx) {
    fx_scale_json = std::to_string(sim.params().fx_scale_log2);
    fx_subgroup_json = sim.params().fx_subgroup ? "true" : "false";
  }
  std::string select_json = "null";
  if (selection != nullptr) {
    std::string probes;
    for (const StrategyProbe& probe : selection->probes) {
      const bool fx = probe.choice.strategy == Strategy::SAtomFx;
      std::string probe_fx = "null";
      if (fx) {
        probe_fx = probe.choice.fx_subgroup ? "true" : "false";
      }
      probes += std::format(
          R"({}{{"strategy": {}, "coop_width": {}, "fx_subgroup": {}, )"
          R"("ms_per_substep": {:.6f}, "rounds": {}}})",
          probes.empty() ? "" : ", ",
          json_string(strategy_name(probe.choice.strategy)),
          probe.choice.coop_width, probe_fx, probe.ms_per_substep,
          probe.rounds);
    }
    select_json = std::format(
        R"({{"gpu_ms": {:.6f}, "wall_ms": {:.3f}, "probe_steps": {}, )"
        R"("rounds": {}, "probes": [{}]}})",
        selection->gpu_ms, selection->wall_ms, kSelectProbeSteps, kSelectRounds,
        probes);
  }
  std::ofstream out(path);
  if (!out) {
    throw std::runtime_error(std::format("cannot write '{}'", path.string()));
  }
  out << std::format(
      "{{\"device\": {}, \"driver\": {}, \"os\": {}, \"kernel\": {}, "
      "\"strategy\": {}, \"coop_width\": {}, \"fx_scale_log2\": {}, "
      "\"fx_subgroup\": {}, "
      "\"scene\": {}, \"particles\": {}, "
      "\"cells\": {}, "
      "\"dt\": {:.9g}, \"steps\": {}, \"warmup_steps\": {}, "
      "\"substeps_per_batch\": {}, \"passes\": {{{}}}, "
      "\"total_gpu_ms\": {:.6f}, \"ms_per_substep\": {:.6f}, "
      "\"wall_ms\": {:.3f}, \"gpu_memory_bytes\": {}, "
      "\"float32_atomic_add\": {}, \"pass_timers\": {}, "
      "\"fuse_grids\": {}, \"dedicated_grid\": {}, "
      "\"placeholder_physics\": {}, \"selection\": {}}}\n",
      json_string(gpu.device_name()), json_string(gpu.driver_info()),
      json_string(kOs), json_string(kernel_name(options.kernel)),
      json_string(strategy_name(sim.params().strategy)),
      sim.params().coop_width, fx_scale_json, fx_subgroup_json,
      json_string(options.scene), sim.num_particles(), sim.params().cells,
      sim.derived().dt, options.steps, options.warmup, kBatch, passes,
      totals.get(kBatchScope), ms_per_substep, wall_ms, sim.gpu_memory_bytes(),
      gpu.float32_atomic_add() ? "true" : "false",
      options.pass_timers ? "true" : "false",
      sim.params().fuse_grids ? "true" : "false",
      gpu.dedicated_grid() ? "true" : "false",
      placeholder_physics(options.kernel) ? "true" : "false", select_json);
  if (!out) {
    throw std::runtime_error(
        std::format("write to '{}' failed", path.string()));
  }
}

// --trace: one CSV row per sample with the GPU state's energies, vertical
// extent, smallest det F and the mean y displacement of the beam-tip layer
// (tip_layer in sim/metrics.hpp); with --check-every, the CPU reference's
// energies and tip displacement at the same step too.
class TraceWriter {
 public:
  TraceWriter(const std::filesystem::path& path, const SimParams& params,
              const Derived& derived, const ParticleState& initial,
              bool with_cpu)
      : out_(path),
        params_(params),
        derived_(derived),
        initial_(initial),
        tip_(tip_layer(initial, derived.dx)),
        with_cpu_(with_cpu),
        path_(path) {
    if (!out_) {
      throw std::runtime_error(
          std::format("cannot open '{}' for writing", path.string()));
    }
    out_ << "step,time_s,kinetic_J,elastic_J,gravitational_J,total_J,"
            "min_y_m,max_y_m,min_det_F,tip_dy_m,min_wall_gap_m,grid_mass_rel_"
            "err";
    if (with_cpu_) {
      out_ << ",cpu_kinetic_J,cpu_elastic_J,cpu_gravitational_J,cpu_total_J,"
              "cpu_tip_dy_m";
    }
    out_ << '\n';
  }

  // `grid`: the GPU grid after the last step (empty for the initial row,
  // before any P2G; the grid_mass_rel_err field is then left empty).
  void row(const ParticleState& gpu_state, const ParticleState* cpu_state,
           std::span<const glm::vec4> grid) {
    const Energies e = energies(gpu_state, params_, derived_);
    double min_y = std::numeric_limits<double>::infinity();
    double max_y = -std::numeric_limits<double>::infinity();
    for (const auto& x : gpu_state.x) {
      min_y = std::min(min_y, x.y);
      max_y = std::max(max_y, x.y);
    }
    out_ << std::format(
        "{},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},{:.9g},"
        "{:.9g},{:.9g},{:.9g}",
        gpu_state.step, gpu_state.time, e.kinetic, e.elastic, e.gravitational,
        e.total, min_y, max_y, check_validity(gpu_state).min_det_F,
        mean_dy(gpu_state, initial_, tip_), min_wall_gap(gpu_state, derived_));
    out_ << ',';
    if (!grid.empty()) {
      out_ << std::format(
          "{:.9g}",
          grid_mass_rel_err(
              grid, derived_.num_grids, derived_.nodes_per_grid,
              static_cast<double>(gpu_state.size()) * derived_.particle_mass));
    }
    if (with_cpu_ && cpu_state != nullptr) {
      const Energies c = energies(*cpu_state, params_, derived_);
      out_ << std::format(",{:.9g},{:.9g},{:.9g},{:.9g},{:.9g}", c.kinetic,
                          c.elastic, c.gravitational, c.total,
                          mean_dy(*cpu_state, initial_, tip_));
    }
    out_ << '\n';
    if (!out_) {
      throw std::runtime_error(
          std::format("write to '{}' failed", path_.string()));
    }
  }

 private:
  std::ofstream out_;
  SimParams params_;
  Derived derived_;
  ParticleState initial_;
  std::vector<uint32_t> tip_;
  bool with_cpu_;
  std::filesystem::path path_;
};

// Compares one GPU state against the CPU reference at `step`, prints one line,
// and returns true iff within spec tolerances and valid.
bool evaluate_checkpoint(uint32_t step, const SimParams& params,
                         const Derived& derived, const ParticleState& result,
                         const ParticleState& reference) {
  const Errors errors = compare(result, reference, params.domain,
                                velocity_scale(params, derived));
  const Validity validity = check_validity(result);
  const bool ok =
      within(errors, kTolerance) && validity.finite && validity.min_det_F > 0.0;
  std::println(
      "check step {:>5} (t={:.6f}s): pos={:.3e} vel={:.3e} F={:.3e} "
      "min_det_F={:.6f} finite={} {}",
      step, result.time, errors.pos_rmse_norm, errors.vel_rel_l2,
      errors.F_rel_fro, validity.min_det_F, validity.finite,
      ok ? "PASS" : "FAIL");
  return ok;
}

// Returns false if --check failed.
bool check_against_cpu(const Options& options, const SimParams& params,
                       ParticleState reference, const ParticleState& result) {
  CpuReference cpu(params);
  cpu.run(reference, options.steps);
  const bool ok = evaluate_checkpoint(options.steps, params, cpu.derived(),
                                      result, reference);
  std::println("check: {}", ok ? "PASS" : "FAIL");
  return ok;
}

int run(GpuContext& gpu, const Options& options) {
  SimParams params{};
  params.cells = options.cells;
  params.kernel = options.kernel;
  params.strategy = options.strategy;
  params.coop_width =
      options.coop_width.value_or(default_coop_width(options.kernel));
  params.fuse_grids = options.fuse_grids;
  params.fx_scale_log2 = options.fx_scale_log2;
  params.fx_subgroup = options.fx_subgroup;
  ParticleState initial;
  try {
    apply_scene_params(params, options.scene);
    initial = make_scene(params, options.scene);
  } catch (const std::invalid_argument& e) {
    std::println(stderr, "ckmpm: {}", e.what());
    return 2;
  }

  std::optional<StrategySelection> selection;
  std::unique_ptr<GpuSimulator> sim_owner;
  if (options.select_strategy) {
    selection = select_strategy(gpu, params, initial);
    params.strategy = selection->choice.strategy;
    params.coop_width = selection->choice.coop_width;
    params.fx_subgroup = selection->choice.fx_subgroup;
    sim_owner = std::move(selection->sim);
  } else {
    sim_owner = GpuSimulator::create(gpu, params, initial);
  }
  const std::unique_ptr<GpuSimulator>& sim = sim_owner;
  std::println(
      "kernel: {}{}", kernel_name(options.kernel),
      placeholder_physics(options.kernel) ? " (placeholder passes)" : "");
  if (selection) {
    for (const StrategyProbe& probe : selection->probes) {
      std::println("select: {:<17} {:.6f} ms/substep (best of {} rounds)",
                   choice_label(probe.choice), probe.ms_per_substep,
                   probe.rounds);
    }
    std::println("select: overhead {:.3f} ms GPU, {:.3f} ms wall",
                 selection->gpu_ms, selection->wall_ms);
  }
  std::println(
      "strategy: {}{}{}{}", strategy_label(params.strategy, params.coop_width),
      params.strategy == Strategy::SAtomFx
          ? std::format(
                " (fixed-point scale 2^{}, {})", params.fx_scale_log2,
                params.fx_subgroup ? "subgroup merge" : "direct atomics")
          : std::string(),
      selection ? " (selected)" : "",
      params.fuse_grids ? ", fused grid dispatch" : "");
  std::println("scene: {} ({} particles, {} cells, dt {:.4g} s)", options.scene,
               sim->num_particles(), params.cells, sim->derived().dt);

  const PoolAndFence pf(gpu);
  if (options.warmup > 0) {
    RecordedBatch warm_full(gpu, pf.pool, *sim,
                            std::min(kBatch, options.warmup), false);
    const uint32_t warm_batches = options.warmup / warm_full.substeps();
    PassTotals discard;
    for (uint32_t b = 0; b < warm_batches; ++b) {
      warm_full.run(gpu, pf.fence, discard);
    }
    if (const uint32_t warm_rest = options.warmup % warm_full.substeps();
        warm_rest != 0) {
      RecordedBatch warm_rem(gpu, pf.pool, *sim, warm_rest, false);
      warm_rem.run(gpu, pf.fence, discard);
    }
    sim->upload(initial);
  }

  // --renderdoc-capture: one extra batch, wrapped in a RenderDoc capture, then
  // back to the initial state (like the warm-up), so nothing below changes.
  if (options.renderdoc_capture) {
    auto renderdoc = RenderDocCapture::attach();
    if (!renderdoc) {
      std::println(stderr, "ckmpm: --renderdoc-capture: {}", renderdoc.error());
      return 2;
    }
    RecordedBatch captured(gpu, pf.pool, *sim, std::min(kBatch, options.steps),
                           true);
    PassTotals discard;
    renderdoc->start(gpu.instance());
    captured.run(gpu, pf.fence, discard);
    const auto path = renderdoc->end(gpu.instance());
    if (!path) {
      std::println(stderr, "ckmpm: --renderdoc-capture: {}", path.error());
      return 2;
    }
    std::println("renderdoc capture: {} ({} substeps)", *path,
                 captured.substeps());
    sim->upload(initial);
  }

  PassTotals totals;
  double wall_ms = 0.0;
  ParticleState result;
  std::optional<uint32_t> first_violation;

  // --record: one frame every `record_interval` steps, the step count closest
  // to 1 / record_fps seconds of simulated time (at least 1).
  uint32_t record_interval = 0;
  std::unique_ptr<FrameRecorder> recorder;
  uint32_t frames_written = 0;
  if (options.record) {
    const double steps_per_frame =
        1.0 / (options.record_fps * sim->derived().dt);
    record_interval = static_cast<uint32_t>(
        std::max(1.0, std::round(std::min(steps_per_frame, 1e9))));
    std::filesystem::create_directories(*options.record);
    recorder = std::make_unique<FrameRecorder>(gpu, *sim, options.record_width,
                                               options.record_height);
  }
  const auto write_frame = [&] {
    recorder->capture(*options.record /
                      std::format("frame_{:05}.ppm", frames_written));
    ++frames_written;
  };

  if (options.check_every || options.trace || options.record) {
    const uint32_t check_interval = options.check_every.value_or(0U);
    const uint32_t trace_interval = options.trace ? options.trace_every : 0U;
    const auto due = [](uint32_t step, uint32_t interval) {
      return interval != 0U && step % interval == 0U;
    };
    const auto next_stop = [&](uint32_t done) {
      uint64_t next = options.steps;
      for (const uint32_t interval :
           {check_interval, trace_interval, record_interval}) {
        if (interval != 0U) {
          next = std::min<uint64_t>(
              next, ((uint64_t{done} / interval) + 1U) * interval);
        }
      }
      return static_cast<uint32_t>(next);
    };
    uint32_t batch_size = std::min(kBatch, options.steps);
    for (const uint32_t interval :
         {check_interval, trace_interval, record_interval}) {
      if (interval != 0U) {
        batch_size = std::min(batch_size, interval);
      }
    }
    RecordedBatch full(gpu, pf.pool, *sim, batch_size, options.pass_timers);
    std::vector<std::unique_ptr<RecordedBatch>> remainders;
    const auto run_segment = [&](uint32_t seg_steps) {
      const uint32_t full_batches = seg_steps / full.substeps();
      const uint32_t rest = seg_steps % full.substeps();
      RecordedBatch* rem = nullptr;
      if (rest != 0) {
        for (const auto& entry : remainders) {
          if (entry->substeps() == rest) {
            rem = entry.get();
            break;
          }
        }
        if (rem == nullptr) {
          remainders.push_back(std::make_unique<RecordedBatch>(
              gpu, pf.pool, *sim, rest, options.pass_timers));
          rem = remainders.back().get();
        }
      }
      const auto t0 = std::chrono::steady_clock::now();
      for (uint32_t b = 0; b < full_batches; ++b) {
        full.run(gpu, pf.fence, totals);
        sim->advance_counters(full.substeps());
      }
      if (rem != nullptr) {
        rem->run(gpu, pf.fence, totals);
        sim->advance_counters(rem->substeps());
      }
      wall_ms += std::chrono::duration<double, std::milli>(
                     std::chrono::steady_clock::now() - t0)
                     .count();
    };

    // The CPU reference steps along only for --check-every; a plain --check
    // with --trace still compares once at the end (check_against_cpu).
    std::optional<CpuReference> cpu;
    if (options.check_every) {
      cpu.emplace(params);
    }
    ParticleState reference = initial;
    std::optional<TraceWriter> trace;
    if (options.trace) {
      trace.emplace(*options.trace, params, sim->derived(), initial,
                    cpu.has_value());
      trace->row(initial, cpu ? &reference : nullptr, {});
    }
    if (recorder) {
      write_frame();
    }
    uint32_t done = 0;
    while (done < options.steps) {
      const uint32_t seg = next_stop(done) - done;
      run_segment(seg);
      if (cpu) {
        cpu->run(reference, seg);
      }
      done += seg;
      result = sim->download();
      const bool last = done == options.steps;
      if (cpu && (due(done, check_interval) || last) &&
          !evaluate_checkpoint(done, params, cpu->derived(), result,
                               reference) &&
          !first_violation) {
        first_violation = done;
      }
      if (trace && (due(done, trace_interval) || last)) {
        const std::vector<glm::vec4> grid = sim->download_grid();
        trace->row(result, cpu ? &reference : nullptr, grid);
      }
      if (recorder && due(done, record_interval)) {
        write_frame();
      }
    }
  } else {
    RecordedBatch full(gpu, pf.pool, *sim, std::min(kBatch, options.steps),
                       options.pass_timers);
    std::unique_ptr<RecordedBatch> remainder;
    const uint32_t full_batches = options.steps / full.substeps();
    if (const uint32_t rest = options.steps % full.substeps(); rest != 0) {
      remainder = std::make_unique<RecordedBatch>(gpu, pf.pool, *sim, rest,
                                                  options.pass_timers);
    }

    const auto wall_start = std::chrono::steady_clock::now();
    for (uint32_t b = 0; b < full_batches; ++b) {
      full.run(gpu, pf.fence, totals);
      sim->advance_counters(full.substeps());
    }
    if (remainder) {
      remainder->run(gpu, pf.fence, totals);
      sim->advance_counters(remainder->substeps());
    }
    wall_ms = std::chrono::duration<double, std::milli>(
                  std::chrono::steady_clock::now() - wall_start)
                  .count();
    result = sim->download();
  }

  const double ms_per_substep = totals.get(kBatchScope) / options.steps;
  if (options.pass_timers) {
    std::println("{:<12} {:>12} {:>16}", "pass", "total ms", "ms/substep");
    for (const auto& [name, ms] : totals.totals) {
      if (name != kBatchScope) {
        std::println("{:<12} {:>12.4f} {:>16.6f}", name, ms,
                     ms / options.steps);
      }
    }
  } else {
    std::println("(--no-pass-timers: per-pass times not measured)");
  }
  std::println("ms/substep (GPU, whole batch): {:.6f}", ms_per_substep);
  std::println("wall ms (submit + wait, {} substeps): {:.3f}", options.steps,
               wall_ms);

  std::println("simulated: {} steps, {:.6f} s", result.step, result.time);
  bool ok = true;
  if (options.check_every) {
    if (first_violation) {
      std::println("first violation: step {}", *first_violation);
    } else {
      std::println("first violation: none");
    }
    ok = !first_violation.has_value();
    std::println("check: {}", ok ? "PASS" : "FAIL");
  } else if (options.check) {
    ok = check_against_cpu(options, params, initial, result);
  }
  if (params.strategy == Strategy::SAtomFx) {
    // A wrapped int32 node sum makes the run meaningless: fail it.
    const uint32_t overflow = sim->download_counters().fx_overflow;
    std::println("fx_overflow: {} node updates{}", overflow,
                 overflow == 0 ? "" : " (FAIL: lower --fx-scale-log2)");
    ok = ok && overflow == 0;
  }
  if (options.trace) {
    std::println("trace: {}", options.trace->string());
  }
  if (options.record) {
    const double frame_s = record_interval * sim->derived().dt;
    std::println(
        "record: {} frames ({}x{}) in {}, one every {} steps ({:.4f} s "
        "simulated, {:.2f} fps at real-time playback)",
        frames_written, options.record_width, options.record_height,
        options.record->string(), record_interval, frame_s, 1.0 / frame_s);
  }
  if (options.dump) {
    save_snapshot(*options.dump, result, snapshot_info(params));
    std::println("snapshot: {}", options.dump->string());
  }
  if (options.bench) {
    write_bench(*options.bench, gpu, options, *sim, totals, ms_per_substep,
                wall_ms, selection ? &*selection : nullptr);
    std::println("bench: {}", options.bench->string());
  }
  return ok ? 0 : 1;
}

}  // namespace

int run_sim(const Options& options) {
#ifdef NDEBUG
  constexpr bool debug_build = false;
#else
  constexpr bool debug_build = true;
#endif
  GpuContextDesc desc{};
  desc.enable_validation = debug_build || options.require_validation;
  desc.require_validation = options.require_validation;
  desc.headless = true;
  desc.adapter_substring = options.adapter;

  auto ctx = GpuContext::create(desc);
  if (!ctx) {
    std::println(stderr, "ckmpm: {}", ctx.error());
    return 3;
  }
  GpuContext& gpu = **ctx;
  std::println("device: {}", gpu.device_name());
  std::println("driver: {}", gpu.driver_info());
  std::println("grid memory: {}", gpu.dedicated_grid()
                                      ? "dedicated (docs/methods/gpu-memory.md)"
                                      : "suballocated");

  int code = 1;
  try {
    code = run(gpu, options);
  } catch (const std::exception& e) {
    std::println(stderr, "ckmpm: {}", e.what());
    code = 1;
  }
  vkDeviceWaitIdle(gpu.device());
  const uint32_t errors = gpu.validation_error_count();
  std::println("validation errors: {}", errors);
  if (errors != 0 && code == 0) {
    code = 1;
  }
  return code;
}

}  // namespace ckmpm
