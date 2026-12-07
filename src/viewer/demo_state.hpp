#pragma once

// Non-GUI state behind the viewer's demo panel: which settings rebuild the
// GPU simulation and which apply live, their validation, and the session log
// of measured timings that the "Q vs CK" table shows. Kept free of ImGui and
// Vulkan so it is unit-tested (tests/test_demo_state.cpp).

#include "sim/sim_params.hpp"

#include <glm/vec3.hpp>

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace ckmpm {

// Spec section 9 runs the viewer at 8 substeps per frame; the panel's speed
// slider goes from 1 to kMaxSubstepsPerFrame (the GPU timer pools are sized
// for it).
inline constexpr uint32_t kDefaultSubstepsPerFrame = 8;
inline constexpr uint32_t kMaxSubstepsPerFrame = 32;
// Grid sizes the panel accepts. Below 8 no scene fits inside the walls (3
// cells each side); above 256 the buffers outgrow laptop GPUs.
inline constexpr uint32_t kMinViewerCells = 8;
inline constexpr uint32_t kMaxViewerCells = 256;

// Settings that change buffer sizes, pipelines or the particle set: changing
// any of them rebuilds the GpuSimulator and restarts the scene.
struct SimSetup {
  std::string scene = "block";
  Kernel kernel = Kernel::Quadratic;
  Strategy strategy = Strategy::GLink;
  uint32_t coop_width = default_coop_width(Kernel::Quadratic);
  uint32_t cells = 32;
  bool operator==(const SimSetup&) const = default;
};

// Material and time-step settings: they only change the uniform buffer, so
// they apply to the running simulation without a restart.
struct LiveParams {
  double E = 1e5;                       // Young's modulus, Pa
  double nu = 0.3;                      // Poisson's ratio
  double rho = 1000;                    // density, kg/m^3
  glm::dvec3 gravity{0.0, -9.81, 0.0};  // m/s^2
  double cfl = 0.3;  // dt = cfl * dx / wave speed, unless dt_override is set
  std::optional<double> dt_override;  // fixed dt in s
  bool operator==(const LiveParams&) const = default;
};

// The live part of `params`.
LiveParams live_params_of(const SimParams& params);
// The live parameters `scene` starts with (SimParams defaults plus
// apply_scene_params). Throws std::invalid_argument for an unknown scene.
LiveParams scene_default_live(std::string_view scene);
// True when `live` differs from `scene_default_live(scene)`.
bool is_material_customized(std::string_view scene, const LiveParams& live);
// SimParams for `setup` with `live` on top of the scene's own parameters
// (pin_x, and E / gravity unless `live` overrides them). Throws
// std::invalid_argument for an unknown scene.
SimParams make_sim_params(const SimSetup& setup, const LiveParams& live);

// Minimum grid cells per axis needed for `scene` to fit inside the domain
// walls / interior cell count.
uint32_t scene_min_cells(std::string_view scene);
// Returns `current_cells` if valid for `scene`, else the smallest standard
// grid preset (>= scene_min_cells).
uint32_t smallest_valid_cells_preset(std::string_view scene,
                                     uint32_t current_cells);

// Why `setup` cannot be built (cells out of range, below scene minimum,
// unknown scene, invalid G-coop width, S-atom without float atomics), or
// nullopt if it can be tried.
std::optional<std::string> check_setup(const SimSetup& setup,
                                       bool float_atomics);
// Why `live` is not a valid material / time step, or nullopt.
std::optional<std::string> check_live(const LiveParams& live);
// Maps raw build/Vulkan exceptions to plain messages for the UI.
std::string human_rebuild_error(std::string_view raw, const SimSetup& setup);
// `setup` switched to `kernel`; a G-coop width at the old kernel's default
// follows to the new kernel's default (16 for CK, 32 for Q).
SimSetup with_kernel(SimSetup setup, Kernel kernel);
// Names of the fields that differ ("scene", "kernel", ...), for messages.
std::vector<std::string_view> setup_changes(const SimSetup& from,
                                            const SimSetup& to);

// Short and descriptive labels used across the panel.
const char* kernel_short(Kernel kernel);  // "Q" / "CK"
const char* kernel_long(Kernel kernel);   // "quadratic MLS-MPM" / ...
const char* strategy_label(Strategy strategy);
const char* strategy_display(Strategy strategy);  // name + short meaning
const char* strategy_help(Strategy strategy);     // one line
// "CK, G-coop/16, 64^3" style summary.
std::string setup_label(const SimSetup& setup);
// One-line description of a scene (empty for unknown names).
std::string_view scene_description(std::string_view scene);

// Outcome and plain-English summary of comparing CK against Q on one setup.
enum class CompareOutcome : uint8_t { CkFaster, CkSlower, Tie };
struct CompareVerdict {
  CompareOutcome outcome = CompareOutcome::Tie;
  std::string sentence;
};
CompareVerdict compare_verdict(double q_ms, double ck_ms);

// Compact 2-3 significant-digit formatting for live timings (no jitter).
std::string format_ms_compact(double ms);
std::string format_pass_time(double ms);

// Frames each of a Q and a CK entry needs before the panel shows their ratio
// (fewer samples are too noisy to show an audience).
inline constexpr uint64_t kMinCompareFrames = 60;

// Per-configuration timings measured during this viewer session: the mean
// simulation GPU time per substep (sum of the simulation pass scopes divided
// by the substeps of that frame) over every frame logged for that setup.
struct TimingEntry {
  SimSetup setup;
  uint32_t particles = 0;
  double sum_ms = 0.0;  // sum of per-frame ms/substep samples
  uint64_t frames = 0;
  [[nodiscard]] double mean_ms() const {
    return frames == 0 ? 0.0 : sum_ms / static_cast<double>(frames);
  }
};

class SessionLog {
 public:
  void add(const SimSetup& setup, uint32_t particles, double ms_per_substep);
  void clear() { entries_.clear(); }
  [[nodiscard]] const std::vector<TimingEntry>& entries() const {
    return entries_;
  }
  [[nodiscard]] const TimingEntry* find(const SimSetup& setup) const;
  // The logged entry for the other kernel that compares with `setup`: same
  // scene, cells and strategy; for G-coop each width is either equal or its
  // kernel's default. nullptr if none was logged.
  [[nodiscard]] const TimingEntry* counterpart(const SimSetup& setup) const;

 private:
  std::vector<TimingEntry> entries_;
};

// True if Q and CK runs of `a` and `b` measure the same scene, grid and
// strategy (see SessionLog::counterpart).
bool comparable_across_kernels(const SimSetup& a, const SimSetup& b);

}  // namespace ckmpm
