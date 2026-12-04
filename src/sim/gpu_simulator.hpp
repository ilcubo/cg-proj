#pragma once

#include "gpu/buffer.hpp"
#include "gpu/commands.hpp"
#include "gpu/compute.hpp"
#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

#include <volk.h>

#include <cstdint>
#include <memory>

namespace ckmpm {

class GpuContext;
class GpuTimer;

// True while the material, p2g and grid_update passes are placeholders and g2p
// is the ballistic stand-in (docs/methods/sim-base.md). Lane B sets it to false
// once the real MPM passes land.
inline constexpr bool kPlaceholderPhysics = true;

// Owns the GPU particle and grid buffers and records the MPM substep passes.
// Buffers are allocated once in create(); nothing is allocated while
// recording.
class GpuSimulator {
 public:
  // Timer scopes one substep records at most: compact kernel = clear_grid x2,
  // material, p2g x2, grid_update x2, g2p.
  static constexpr uint32_t kMaxScopesPerSubstep = 8;

  // Uploads `initial`. Throws std::runtime_error / std::invalid_argument on
  // failure (Vulkan errors, empty state).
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

  // Replaces the particle state (and the step counter / time) with `state`;
  // the particle count must not change. Synchronous.
  void upload(const ParticleState& state);
  // Reads the particle state back (float -> double). Synchronous; the caller
  // makes sure no recorded work is still running.
  [[nodiscard]] ParticleState download();

  // vec4 per particle (xyz in m); for drawing.
  [[nodiscard]] const Buffer& positions() const { return x_; }
  [[nodiscard]] uint32_t num_particles() const { return num_particles_; }
  [[nodiscard]] const Derived& derived() const { return derived_; }
  [[nodiscard]] const SimParams& params() const { return params_; }

 private:
  GpuSimulator(GpuContext& context, const SimParams& params,
               uint32_t num_particles);

  SimParams params_;
  Derived derived_;
  uint32_t num_particles_;
  uint64_t step_ = 0;
  double time_ = 0.0;

  OneShot one_shot_;
  Buffer uniforms_;
  Buffer x_, v_, F_, C_;
  Buffer grid_;
  DescriptorSet set_;
  ComputePipeline clear_grid_, material_, p2g_, grid_update_, g2p_;
};

}  // namespace ckmpm
