#include "sim/gpu_simulator.hpp"

#include "gpu/barrier.hpp"
#include "gpu/context.hpp"
#include "gpu/timer.hpp"
#include "shared/sim_shared.h"

#include <ckmpm/shaders.hpp>

#include <array>
#include <cstddef>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace ckmpm {

namespace {

constexpr VkDeviceSize kVec4 = 4 * sizeof(float);
constexpr VkDeviceSize kCounterCount = 4;

std::array<BindingDesc, 10> bindings(
    const Buffer& uniforms, const Buffer& x, const Buffer& v, const Buffer& F,
    const Buffer& C, const Buffer& grid, const Buffer& affine,
    const Buffer& bin_head, const Buffer& bin_next, const Buffer& counters) {
  return {{
      {.binding = gpu::kBindUniforms,
       .type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
       .buffer = &uniforms},
      {.binding = gpu::kBindX,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &x},
      {.binding = gpu::kBindV,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &v},
      {.binding = gpu::kBindF,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &F},
      {.binding = gpu::kBindC,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &C},
      {.binding = gpu::kBindGrid,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &grid},
      {.binding = gpu::kBindAffine,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &affine},
      {.binding = gpu::kBindBinHead,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &bin_head},
      {.binding = gpu::kBindBinNext,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &bin_next},
      {.binding = gpu::kBindCounters,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &counters},
  }};
}

// One vec4 per particle (w = 0).
std::vector<float> pack_vectors(const std::vector<glm::dvec3>& in) {
  std::vector<float> out(in.size() * 4, 0.0F);
  for (size_t p = 0; p < in.size(); ++p) {
    for (int a = 0; a < 3; ++a) {
      out[(4 * p) + static_cast<size_t>(a)] = static_cast<float>(in[p][a]);
    }
  }
  return out;
}

// Three vec4 columns per particle (w = 0).
std::vector<float> pack_matrices(const std::vector<glm::dmat3>& in) {
  std::vector<float> out(in.size() * 12, 0.0F);
  for (size_t p = 0; p < in.size(); ++p) {
    for (int c = 0; c < 3; ++c) {
      for (int r = 0; r < 3; ++r) {
        out[(12 * p) + static_cast<size_t>((4 * c) + r)] =
            static_cast<float>(in[p][c][r]);
      }
    }
  }
  return out;
}

void unpack_vectors(std::span<const float> in, std::vector<glm::dvec3>& out) {
  for (size_t p = 0; p < out.size(); ++p) {
    out[p] = glm::dvec3(in[4 * p], in[(4 * p) + 1], in[(4 * p) + 2]);
  }
}

void unpack_matrices(std::span<const float> in, std::vector<glm::dmat3>& out) {
  for (size_t p = 0; p < out.size(); ++p) {
    for (int c = 0; c < 3; ++c) {
      for (int r = 0; r < 3; ++r) {
        out[p][c][r] = in[(12 * p) + static_cast<size_t>((4 * c) + r)];
      }
    }
  }
}

std::span<const std::byte> bytes_of(const std::vector<float>& v) {
  return std::as_bytes(std::span(v));
}

uint32_t checked_count(const ParticleState& state) {
  if (state.size() == 0 || state.size() > UINT32_MAX / 12) {
    throw std::invalid_argument("GpuSimulator: particle count out of range");
  }
  if (state.v.size() != state.size() || state.F.size() != state.size() ||
      state.C.size() != state.size()) {
    throw std::invalid_argument("GpuSimulator: inconsistent particle arrays");
  }
  return static_cast<uint32_t>(state.size());
}

}  // namespace

GpuSimulator::GpuSimulator(GpuContext& context, const SimParams& params,
                           uint32_t num_particles)
    : params_(params),
      derived_(derive(params)),
      num_particles_(num_particles),
      one_shot_(context),
      uniforms_(Buffer::device_local(context, sizeof(gpu::SimUniforms),
                                     VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT)),
      x_(Buffer::device_local(context, kVec4 * num_particles,
                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      v_(Buffer::device_local(context, kVec4 * num_particles,
                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      F_(Buffer::device_local(context, 3 * kVec4 * num_particles,
                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      C_(Buffer::device_local(context, 3 * kVec4 * num_particles,
                              VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      affine_(Buffer::device_local(context, 3 * kVec4 * num_particles,
                                   VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      grid_(Buffer::device_local(
          context,
          kVec4 * VkDeviceSize{derived_.num_grids} * derived_.nodes_per_grid,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      bin_head_(Buffer::device_local(context,
                                     sizeof(uint32_t) *
                                         VkDeviceSize{derived_.num_grids} *
                                         derived_.nodes_per_grid,
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      bin_next_(Buffer::device_local(
          context,
          sizeof(uint32_t) * VkDeviceSize{derived_.num_grids} * num_particles,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      counters_(Buffer::device_local(context, kCounterCount * sizeof(uint32_t),
                                     VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      set_(context, bindings(uniforms_, x_, v_, F_, C_, grid_, affine_,
                             bin_head_, bin_next_, counters_)),
      clear_grid_(context, shaders::clear_grid_comp, set_.layout(),
                  sizeof(gpu::SimPush)),
      material_(context, shaders::material_comp, set_.layout(),
                sizeof(gpu::SimPush)),
      p2g_(context, shaders::p2g_comp, set_.layout(), sizeof(gpu::SimPush)),
      grid_update_(context, shaders::grid_update_comp, set_.layout(),
                   sizeof(gpu::SimPush)),
      g2p_(context, shaders::g2p_comp, set_.layout(), sizeof(gpu::SimPush)) {
  const gpu::SimUniforms uniforms =
      make_uniforms(params_, derived_, num_particles_);
  one_shot_.upload(uniforms_, std::as_bytes(std::span(&uniforms, size_t{1})));
}

GpuSimulator::~GpuSimulator() = default;

std::unique_ptr<GpuSimulator> GpuSimulator::create(
    GpuContext& context, const SimParams& params,
    const ParticleState& initial) {
  if (params.strategy != Strategy::GLink) {
    throw std::invalid_argument(
        "GpuSimulator: only Strategy::GLink is implemented");
  }
  const uint32_t count = checked_count(initial);
  // Checked before anything is allocated.
  check_dispatch(count, context.max_compute_groups_x(), "particles");
  check_dispatch(derive(params).nodes_per_grid, context.max_compute_groups_x(),
                 "grid nodes");
  std::unique_ptr<GpuSimulator> sim(new GpuSimulator(context, params, count));
  sim->upload(initial);
  return sim;
}

void GpuSimulator::record(VkCommandBuffer cmd, GpuTimer* timer,
                          uint32_t substeps) const {
  const uint32_t particle_groups = groups_for(num_particles_);
  const uint32_t node_groups = groups_for(derived_.nodes_per_grid);
  const VkDescriptorSet set = set_.set();

  const auto pass = [&](std::string_view name, const ComputePipeline& pipeline,
                        const gpu::SimPush& push, uint32_t groups) {
    // Covers the previous pass, and the previous submission at the start.
    compute_to_compute(cmd);
    const uint32_t scope = timer != nullptr ? timer->begin(cmd, name) : 0;
    pipeline.dispatch(cmd, set, &push, groups);
    if (timer != nullptr) {
      timer->end(cmd, scope);
    }
  };

  for (uint32_t s = 0; s < substeps; ++s) {
    for (uint32_t g = 0; g < derived_.num_grids; ++g) {
      pass("clear_grid", clear_grid_, {.grid = g, .substep = s}, node_groups);
    }
    pass("material", material_, {.grid = 0, .substep = s}, particle_groups);
    for (uint32_t g = 0; g < derived_.num_grids; ++g) {
      pass("p2g", p2g_, {.grid = g, .substep = s}, node_groups);
    }
    for (uint32_t g = 0; g < derived_.num_grids; ++g) {
      pass("grid_update", grid_update_, {.grid = g, .substep = s}, node_groups);
    }
    pass("g2p", g2p_, {.grid = 0, .substep = s}, particle_groups);
  }
}

void GpuSimulator::advance_counters(uint32_t substeps) {
  step_ += substeps;
  time_ = static_cast<double>(step_) * derived_.dt;
}

void GpuSimulator::upload(const ParticleState& state) {
  if (checked_count(state) != num_particles_) {
    throw std::invalid_argument("GpuSimulator::upload: particle count changed");
  }
  one_shot_.upload(x_, bytes_of(pack_vectors(state.x)));
  one_shot_.upload(v_, bytes_of(pack_vectors(state.v)));
  one_shot_.upload(F_, bytes_of(pack_matrices(state.F)));
  one_shot_.upload(C_, bytes_of(pack_matrices(state.C)));
  const std::array<uint32_t, kCounterCount> zero_counters{};
  one_shot_.upload(counters_, std::as_bytes(std::span(zero_counters)));
  step_ = state.step;
  time_ = state.time;
}

ParticleState GpuSimulator::download() {
  ParticleState state = ParticleState::with_count(num_particles_);
  std::vector<float> vectors(size_t{4} * num_particles_);
  std::vector<float> matrices(size_t{12} * num_particles_);
  one_shot_.download(x_, std::as_writable_bytes(std::span(vectors)));
  unpack_vectors(vectors, state.x);
  one_shot_.download(v_, std::as_writable_bytes(std::span(vectors)));
  unpack_vectors(vectors, state.v);
  one_shot_.download(F_, std::as_writable_bytes(std::span(matrices)));
  unpack_matrices(matrices, state.F);
  one_shot_.download(C_, std::as_writable_bytes(std::span(matrices)));
  unpack_matrices(matrices, state.C);
  state.step = step_;
  state.time = time_;
  return state;
}

std::vector<glm::vec4> GpuSimulator::download_grid() {
  const size_t total =
      static_cast<size_t>(derived_.num_grids) * derived_.nodes_per_grid;
  std::vector<glm::vec4> out(total);
  one_shot_.download(grid_, std::as_writable_bytes(std::span(out)));
  return out;
}

SimCounters GpuSimulator::download_counters() {
  std::array<uint32_t, kCounterCount> raw{};
  one_shot_.download(counters_, std::as_writable_bytes(std::span(raw)));
  return {.invalid_j = raw[0], .clamps = raw[1]};
}

}  // namespace ckmpm
