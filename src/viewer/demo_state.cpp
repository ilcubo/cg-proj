#include "viewer/demo_state.hpp"

#include "sim/scene.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <format>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ckmpm {

namespace {

bool known_scene(std::string_view scene) {
  return std::ranges::find(scene_names(), scene) != scene_names().end();
}

bool finite(const glm::dvec3& v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

bool contains_any(std::string_view haystack,
                  std::initializer_list<std::string_view> needles) {
  return std::ranges::any_of(needles, [haystack](std::string_view needle) {
    return haystack.contains(needle);
  });
}

}  // namespace

LiveParams live_params_of(const SimParams& params) {
  return LiveParams{.E = params.E,
                    .nu = params.nu,
                    .rho = params.rho,
                    .gravity = params.gravity,
                    .cfl = params.cfl,
                    .dt_override = params.dt_override};
}

LiveParams scene_default_live(std::string_view scene) {
  SimParams p{};
  apply_scene_params(p, scene);
  return live_params_of(p);
}

bool is_material_customized(std::string_view scene, const LiveParams& live) {
  return live != scene_default_live(scene);
}

SimParams make_sim_params(const SimSetup& setup, const LiveParams& live) {
  SimParams p{};
  p.cells = setup.cells;
  p.kernel = setup.kernel;
  p.strategy = setup.strategy;
  p.coop_width = setup.coop_width;
  apply_scene_params(p, setup.scene);
  p.E = live.E;
  p.nu = live.nu;
  p.rho = live.rho;
  p.gravity = live.gravity;
  p.cfl = live.cfl;
  p.dt_override = live.dt_override;
  return p;
}

uint32_t scene_min_cells(std::string_view scene) {
  if (scene == "block") {
    return 15;
  }
  if (scene == "jelly" || scene == "jelly-wall" || scene == "clustered") {
    return 8;
  }
  if (scene == "cantilever" || scene == "cantilever-small" ||
      scene == "jelly-collide") {
    return 24;
  }
  if (scene == "uniform") {
    return 31;
  }
  return kMinViewerCells;
}

uint32_t smallest_valid_cells_preset(std::string_view scene,
                                     uint32_t current_cells) {
  const uint32_t min_cells = scene_min_cells(scene);
  if (current_cells >= min_cells) {
    return current_cells;
  }
  constexpr std::array<uint32_t, 6> kPresets{16, 32, 48, 64, 96, 128};
  for (const uint32_t preset : kPresets) {
    if (preset >= min_cells) {
      return preset;
    }
  }
  return min_cells;
}

std::optional<std::string> check_setup(const SimSetup& setup,
                                       bool float_atomics) {
  if (!known_scene(setup.scene)) {
    return std::format("unknown scene '{}'", setup.scene);
  }
  if (setup.cells < kMinViewerCells || setup.cells > kMaxViewerCells) {
    return std::format("grid cells must be in [{}, {}], got {}",
                       kMinViewerCells, kMaxViewerCells, setup.cells);
  }
  const uint32_t min_cells = scene_min_cells(setup.scene);
  if (setup.cells < min_cells) {
    return std::format("{} needs at least {} cells per axis (got {})",
                       setup.scene, min_cells, setup.cells);
  }
  if (setup.strategy == Strategy::GCoop &&
      !valid_coop_width(setup.coop_width)) {
    return std::format("G-coop width must be 8, 16, 32, 64 or 128, got {}",
                       setup.coop_width);
  }
  if (setup.strategy == Strategy::SAtom && !float_atomics) {
    return std::string(
        "S-atom requires float atomic add, which this GPU does not support");
  }
  return std::nullopt;
}

std::optional<std::string> check_live(const LiveParams& live) {
  if (!(live.E > 0.0) || !std::isfinite(live.E)) {
    return std::string("Young's modulus E must be > 0");
  }
  if (!(live.nu > -1.0) || !(live.nu < 0.5)) {
    return std::string("Poisson's ratio must be in (-1, 0.5)");
  }
  if (!(live.rho > 0.0) || !std::isfinite(live.rho)) {
    return std::string("density must be > 0");
  }
  if (!finite(live.gravity)) {
    return std::string("gravity must be finite");
  }
  if (!(live.cfl > 0.0) || !(live.cfl <= 1.0)) {
    return std::string("CFL number must be in (0, 1]");
  }
  if (live.dt_override &&
      (!(*live.dt_override > 0.0) || !std::isfinite(*live.dt_override))) {
    return std::string("fixed dt must be > 0");
  }
  return std::nullopt;
}

std::string human_rebuild_error(std::string_view raw, const SimSetup& setup) {
  if (contains_any(raw, {"OUT_OF_DEVICE_MEMORY", "OUT_OF_HOST_MEMORY",
                         "vmaCreate", "out of memory"})) {
    return std::format("Not enough GPU memory for {}\u00b3; try a smaller grid",
                       setup.cells);
  }
  if (contains_any(raw, {"make_block", "outside the walls", "probe scene",
                         "uniform probe", "clump side"})) {
    return std::format("{} needs at least {} cells per axis", setup.scene,
                       scene_min_cells(setup.scene));
  }
  if (contains_any(raw, {"shaderBufferFloat32AtomicAdd", "float atomics"})) {
    return {
        "S-atom requires float atomic add, which this GPU does not support"};
  }
  if (raw.empty()) {
    return {"Rebuild failed; kept the active simulation"};
  }
  return std::string(raw);
}

SimSetup with_kernel(SimSetup setup, Kernel kernel) {
  if (setup.coop_width == default_coop_width(setup.kernel)) {
    setup.coop_width = default_coop_width(kernel);
  }
  setup.kernel = kernel;
  return setup;
}

std::vector<std::string_view> setup_changes(const SimSetup& from,
                                            const SimSetup& to) {
  std::vector<std::string_view> changed;
  if (from.scene != to.scene) {
    changed.emplace_back("scene");
  }
  if (from.kernel != to.kernel) {
    changed.emplace_back("kernel");
  }
  if (from.strategy != to.strategy) {
    changed.emplace_back("strategy");
  }
  if (from.coop_width != to.coop_width && to.strategy == Strategy::GCoop) {
    changed.emplace_back("G-coop width");
  }
  if (from.cells != to.cells) {
    changed.emplace_back("cells");
  }
  return changed;
}

const char* kernel_short(Kernel kernel) {
  return kernel == Kernel::Compact ? "CK" : "Q";
}

const char* kernel_long(Kernel kernel) {
  return kernel == Kernel::Compact ? "CK-MPM (compact kernel, 2 grids)"
                                   : "quadratic MLS-MPM (1 grid)";
}

const char* strategy_label(Strategy strategy) {
  switch (strategy) {
    case Strategy::GLink:
      return "G-link";
    case Strategy::GCoop:
      return "G-coop";
    case Strategy::GCser:
      return "G-cser";
    case Strategy::SAtom:
      return "S-atom";
    case Strategy::SAtomFx:
      return "S-atom-fx";
  }
  return "?";
}

const char* strategy_display(Strategy strategy) {
  switch (strategy) {
    case Strategy::GLink:
      return "G-link \u2014 gather, linked lists";
    case Strategy::GCoop:
      return "G-coop \u2014 gather, cooperative";
    case Strategy::GCser:
      return "G-cser \u2014 gather, contiguous serial";
    case Strategy::SAtom:
      return "S-atom \u2014 scatter, float atomics";
    case Strategy::SAtomFx:
      return "S-atom-fx \u2014 scatter, fixed-point int atomics";
  }
  return "?";
}

const char* strategy_help(Strategy strategy) {
  switch (strategy) {
    case Strategy::GLink:
      return "Gather: one thread per grid node walks linked lists of nearby "
             "particles (baseline)";
    case Strategy::GCoop:
      return "Gather: contiguous bins, a workgroup of W threads per node "
             "reduces in shared memory";
    case Strategy::GCser:
      return "Gather: G-coop's contiguous bins, one thread per node (ablation)";
    case Strategy::SAtom:
      return "Scatter: one thread per particle, float atomic adds to the grid";
    case Strategy::SAtomFx:
      return "Scatter: S-atom with fixed-point integer atomics (any GPU; "
             "reproducible sums)";
  }
  return "";
}

std::string setup_label(const SimSetup& setup) {
  std::string strategy = strategy_label(setup.strategy);
  if (setup.strategy == Strategy::GCoop) {
    strategy += std::format("/{}", setup.coop_width);
  }
  return std::format("{}, {}, {}^3", kernel_short(setup.kernel), strategy,
                     setup.cells);
}

std::string_view scene_description(std::string_view scene) {
  if (scene == "block") {
    return "Elastic block dropped from rest onto the floor";
  }
  if (scene == "jelly") {
    return "Jelly cube thrown down at 1 m/s";
  }
  if (scene == "cantilever") {
    return "Soft beam pinned at the left wall, sagging under gravity";
  }
  if (scene == "cantilever-small") {
    return "Stiff beam (E = 5 MPa): small deflection, compare to beam theory";
  }
  if (scene == "uniform") {
    return "Scheduling probe: 1 particle per cell, spread over the grid";
  }
  if (scene == "clustered") {
    return "Scheduling probe: same count packed 64 per cell in 4 clumps";
  }
  if (scene == "jelly-wall") {
    return "Jelly cube hits the left wall at 2.5 m/s, no gravity";
  }
  if (scene == "jelly-collide") {
    return "Two jelly cubes collide head-on at 2.5 m/s each, no gravity";
  }
  return {};
}

CompareVerdict compare_verdict(double q_ms, double ck_ms) {
  if (!(q_ms > 0.0) || !(ck_ms > 0.0) || !std::isfinite(q_ms) ||
      !std::isfinite(ck_ms)) {
    return CompareVerdict{.outcome = CompareOutcome::Tie,
                          .sentence = "Waiting for valid timings"};
  }
  const double rel = (q_ms - ck_ms) / q_ms;
  if (std::abs(rel) <= 0.005) {
    return CompareVerdict{.outcome = CompareOutcome::Tie,
                          .sentence = "CK and Q match (~0%)"};
  }
  if (ck_ms < q_ms) {
    const double pct = rel * 100.0;
    std::string text = pct >= 10.0
                           ? std::format("CK is {:.0f}% faster than Q", pct)
                           : std::format("CK is {:.1f}% faster than Q", pct);
    return CompareVerdict{.outcome = CompareOutcome::CkFaster,
                          .sentence = std::move(text)};
  }
  const double ratio = ck_ms / q_ms;
  return CompareVerdict{
      .outcome = CompareOutcome::CkSlower,
      .sentence = std::format("CK is {:.2f}\u00d7 slower than Q", ratio)};
}

std::string format_ms_compact(double ms) {
  if (!(ms >= 0.0) || !std::isfinite(ms)) {
    return "—";
  }
  if (ms < 10.0) {
    return std::format("{:.2f} ms", ms);
  }
  if (ms < 100.0) {
    return std::format("{:.1f} ms", ms);
  }
  return std::format("{:.0f} ms", ms);
}

std::string format_pass_time(double ms) {
  if (!(ms >= 0.0) || !std::isfinite(ms)) {
    return "—";
  }
  if (ms < 1.0) {
    return std::format("{:.0f} \u00b5s", ms * 1000.0);
  }
  return format_ms_compact(ms);
}

bool comparable_across_kernels(const SimSetup& a, const SimSetup& b) {
  if (a.kernel == b.kernel || a.scene != b.scene || a.cells != b.cells ||
      a.strategy != b.strategy) {
    return false;
  }
  if (a.strategy != Strategy::GCoop) {
    return true;
  }
  const bool a_default = a.coop_width == default_coop_width(a.kernel);
  const bool b_default = b.coop_width == default_coop_width(b.kernel);
  return a.coop_width == b.coop_width || (a_default && b_default);
}

void SessionLog::add(const SimSetup& setup, uint32_t particles,
                     double ms_per_substep) {
  if (!(ms_per_substep >= 0.0) || !std::isfinite(ms_per_substep)) {
    return;
  }
  auto it = std::ranges::find(entries_, setup, &TimingEntry::setup);
  if (it == entries_.end()) {
    entries_.push_back(TimingEntry{.setup = setup, .particles = particles});
    it = std::prev(entries_.end());
  }
  it->particles = particles;
  it->sum_ms += ms_per_substep;
  ++it->frames;
}

const TimingEntry* SessionLog::find(const SimSetup& setup) const {
  const auto it = std::ranges::find(entries_, setup, &TimingEntry::setup);
  return it == entries_.end() ? nullptr : &*it;
}

const TimingEntry* SessionLog::counterpart(const SimSetup& setup) const {
  const TimingEntry* best = nullptr;
  for (const TimingEntry& e : entries_) {
    if (comparable_across_kernels(setup, e.setup) &&
        (best == nullptr || e.frames > best->frames)) {
      best = &e;
    }
  }
  return best;
}

}  // namespace ckmpm
