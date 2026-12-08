#pragma once

#include "gpu/buffer.hpp"
#include "gpu/commands.hpp"
#include "gpu/compute.hpp"
#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

#include <glm/vec4.hpp>
#include <volk.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace ckmpm {

class GpuContext;
class GpuTimer;

// Validity/safety counters accumulated on the GPU (reset on upload).
struct SimCounters {
  uint32_t invalid_j = 0;  // particles with det(F) <= 0 in material pass
  uint32_t clamps = 0;     // particles clamped to domain walls in g2p pass
  // S-atom-fx: node updates whose int32 sums came within 2x of the int32
  // range or wrapped (grid_update.comp).
  uint32_t fx_overflow = 0;
};

// Block counts for the 3-level Blelloch exclusive prefix scan over
// `nodes_per_grid` bins (up to kScanBlockSize^3 = 16,777,216 bins).
struct ScanPlan {
  uint32_t level0_blocks = 0;
  uint32_t level1_blocks = 0;
  uint32_t level2_blocks = 0;
  uint32_t num_levels = 0;
};

// Computes the Blelloch scan block counts for `count` bins. Throws
// std::invalid_argument if count == 0 or count > kScanBlockSize^3.
ScanPlan make_scan_plan(uint32_t count);

// Upper-bound binary search mapping a flat particle index `k` to its bin
// given exclusive prefix sums `prefix` (skipping zero-count bins).
uint32_t find_bin_for_item(std::span<const uint32_t> prefix, uint32_t k);

// SPIR-V of G-coop P2G at `width` threads per node (one shader per width;
// shaders/p2g_gcoop_w<W>.comp). Throws std::invalid_argument unless
// valid_coop_width(width).
std::span<const uint32_t> p2g_gcoop_shader(uint32_t width);

// Owns the GPU particle and grid buffers and records the MPM substep passes.
// Buffers are allocated once in create(); nothing is allocated while
// recording.
class GpuSimulator {
 public:
  // Timer scopes one substep records at most: compact kernel + G-coop =
  // clear_grid x2, material, bins_clear, bins_count, bins_scan, bins_fill,
  // p2g x2, grid_update x2, g2p.
  static constexpr uint32_t kMaxScopesPerSubstep = 12;

  // Uploads `initial`. Throws std::runtime_error / std::invalid_argument on
  // failure (Vulkan errors, empty state, more particles or grid nodes than
  // one dispatch can cover on this device).
  static std::unique_ptr<GpuSimulator> create(GpuContext& context,
                                              const SimParams& params,
                                              const ParticleState& initial);

  ~GpuSimulator();
  GpuSimulator(const GpuSimulator&) = delete;
  GpuSimulator& operator=(const GpuSimulator&) = delete;

  // Records `substeps` substeps: per substep the passes clear_grid, material,
  // p2g, grid_update, g2p (the compact kernel runs clear_grid, p2g and
  // grid_update once per grid), each in a timer scope of that name when
  // `timer` is non-null, with a compute-to-compute barrier before every
  // pass. Does not reset the timer. The step counter is not touched: call
  // advance_counters() after the submission has run.
  void record(VkCommandBuffer cmd, GpuTimer* timer, uint32_t substeps) const;

  void advance_counters(uint32_t substeps);

  // Replaces the material and time-step parameters (E, nu, rho, gravity, cfl,
  // dt_override) and re-uploads the uniforms; the particle state and the
  // step counter are kept, and the simulated time continues at the new dt.
  // Throws std::invalid_argument if anything that sizes buffers or picks
  // pipelines differs (cells, ppc, domain, kernel, strategy, coop_width,
  // pin_x) or the parameters are invalid. Synchronous; the caller makes sure
  // no recorded work is still running.
  void set_live_params(const SimParams& params);

  // Replaces the particle state (and the step counter / time) with `state`;
  // the particle count must not change. Synchronous.
  void upload(const ParticleState& state);
  // Reads the particle state back (float -> double). Synchronous; the caller
  // makes sure no recorded work is still running.
  [[nodiscard]] ParticleState download();
  // Reads the grid buffer back (xyz momentum/velocity, w mass;
  // num_grids * nodes_per_grid entries). Synchronous.
  [[nodiscard]] std::vector<glm::vec4> download_grid();
  // Reads the GPU safety counters back. Synchronous.
  [[nodiscard]] SimCounters download_counters();

  // vec4 per particle (xyz in m); for drawing.
  [[nodiscard]] const Buffer& positions() const { return x_; }
  [[nodiscard]] uint32_t num_particles() const { return num_particles_; }
  [[nodiscard]] const Derived& derived() const { return derived_; }
  [[nodiscard]] const SimParams& params() const { return params_; }
  // Substeps run and simulated time (s) since the last upload().
  [[nodiscard]] uint64_t step() const { return step_; }
  [[nodiscard]] double time() const { return time_; }
  [[nodiscard]] VkDeviceSize gpu_memory_bytes() const {
    return gpu_memory_bytes_;
  }

 private:
  GpuSimulator(GpuContext& context, const SimParams& params,
               uint32_t num_particles, ScanPlan scan_plan);

  SimParams params_;
  Derived derived_;
  uint32_t num_particles_;
  ScanPlan scan_plan_;
  uint64_t step_ = 0;
  double time_ = 0.0;
  // time_ = time_base_ + (step_ - step_base_) * dt; both are 0 after upload()
  // and move to the current step when set_live_params() changes dt.
  uint64_t step_base_ = 0;
  double time_base_ = 0.0;

  OneShot one_shot_;
  Buffer uniforms_;
  Buffer x_, v_, F_, C_;
  Buffer affine_;
  Buffer grid_;
  Buffer bin_head_, bin_next_;
  Buffer counters_;
  Buffer bin_count_, bin_offset_, bin_cursor_, bin_indices_;
  Buffer bin_scan_l1_, bin_scan_l2_;
  VkDeviceSize gpu_memory_bytes_ = 0;
  DescriptorSet set_;
  struct GCoopPipelines {
    GCoopPipelines(GpuContext& context, VkDescriptorSetLayout set_layout);
    ComputePipeline bins_clear;
    ComputePipeline bins_count;
    ComputePipeline bins_scan_block;
    ComputePipeline bins_scan_add;
    ComputePipeline bins_fill;
  };

  ComputePipeline clear_grid_, material_, p2g_, grid_update_, g2p_;
  std::optional<GCoopPipelines> gcoop_;
};

}  // namespace ckmpm
