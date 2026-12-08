#pragma once

#include "sim/sim_params.hpp"

#include <cstdint>
#include <filesystem>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace ckmpm {

// Command-line options for the ckmpm executable.
struct Options {
  bool selftest = false;  // --selftest: headless GPU check, then exit
  bool headless = false;  // --headless: no window
  bool require_validation =
      false;  // --require-validation: missing layers is an error
  std::optional<std::string>
      adapter;  // --adapter <name>: pick GPU by name substring
  // Verification aids (not in the original brief): run the viewer unattended.
  std::optional<uint32_t>
      frames;  // --frames <n>: render n frames (n > 0), then exit
  bool exercise_window =
      false;  // --exercise-window: resize/maximize/minimize the window
  bool fullscreen = false;  // --fullscreen: viewer window fullscreen
  // --presentation: start the viewer in presentation mode (panels hidden).
  bool presentation = false;
  // --exercise-ui: drive the panel's rebuild, material, playback and view
  // actions on a fixed schedule (verification aid, like --exercise-window).
  bool exercise_ui = false;

  // Simulation (--run is a headless run; the viewer also uses kernel,
  // strategy and scene).
  bool run = false;  // --run: headless simulation run, then exit
  Kernel kernel = Kernel::Quadratic;    // --kernel q|ck
  Strategy strategy = Strategy::GLink;  // --strategy glink|...|satomfx
  // --strategy select (--run only): pick the strategy at start-up by timing
  // each candidate (select_strategy); `strategy` is then ignored.
  bool select_strategy = false;
  // --coop-width <n>: G-coop threads per node (8, 16, 32, 64 or 128; needs
  // --strategy gcoop). Unset: default_coop_width(kernel).
  std::optional<uint32_t> coop_width;
  // --fx-scale-log2 <n>: S-atom-fx fixed-point scale 2^n, n in [8, 28]
  // (needs --strategy satomfx; default kDefaultFxScaleLog2).
  uint32_t fx_scale_log2 = kDefaultFxScaleLog2;
  // --fx-no-subgroup: S-atom-fx without subgroup merging (ablation).
  bool fx_subgroup = true;
  std::string scene = "block";  // --scene <name>
  uint32_t cells = 32;          // --cells <n>, n > 0 (--run and the viewer)
  uint32_t steps = 100;         // --steps <n>, n > 0
  uint32_t warmup = 0;          // --warmup <n>, n >= 0
  std::optional<std::filesystem::path> dump;   // --dump <file.ckps>
  std::optional<std::filesystem::path> bench;  // --bench <file.json>
  bool check = false;  // --check: compare against the CPU reference
  std::optional<uint32_t> check_every;  // --check-every <n>: compare every n
                                        // steps (implies --check)
  // --trace <file.csv>: write energies, extents and probes every
  // --trace-every <n> steps (default 100; needs --trace).
  std::optional<std::filesystem::path> trace;
  uint32_t trace_every = 100;
  // --no-pass-timers: time only whole batches (no per-pass timestamps, so
  // nothing is inserted between passes).
  bool pass_timers = true;
  // --fuse-grids: one dispatch over every grid for the per-grid passes
  // (SimParams::fuse_grids; only changes CK, which has two grids).
  bool fuse_grids = false;
  // --renderdoc-capture: under RenderDoc, capture one extra batch of substeps
  // (pass timers on, so every pass carries its debug label) after warm-up,
  // then restore the initial state; the measured run is unchanged.
  bool renderdoc_capture = false;
  // --record <dir>: write a PPM frame of the particles (default camera) every
  // 1 / --record-fps seconds of simulated time, at --record-size (WxH, both
  // even). Rendering is outside the timed batches. Encode with ffmpeg.
  std::optional<std::filesystem::path> record;
  uint32_t record_fps = 30;
  uint32_t record_width = 1280;
  uint32_t record_height = 720;
};

// Parses "WxH" with 16 <= W, H <= 8192, both even (yuv420p video needs even
// sizes). Returns nullopt on bad input.
std::optional<std::pair<uint32_t, uint32_t>> parse_size(std::string_view text);

// Parses arguments (without argv[0]). Returns an error message on bad input.
std::expected<Options, std::string> parse_cli(
    std::span<const std::string_view> args);

}  // namespace ckmpm
