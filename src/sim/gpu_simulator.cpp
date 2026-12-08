#include "sim/gpu_simulator.hpp"

#include "gpu/barrier.hpp"
#include "gpu/context.hpp"
#include "gpu/timer.hpp"
#include "shared/sim_shared.h"

#include <ckmpm/shaders.hpp>

#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <span>
#include <stdexcept>
#include <string_view>
#include <vector>

namespace ckmpm {

namespace {

constexpr VkDeviceSize kVec4 = 4 * sizeof(float);
constexpr VkDeviceSize kCounterCount = 4;
constexpr VkDeviceSize kPlaceholderBytes = sizeof(uint32_t);
constexpr uint32_t kMaxScanElements =
    gpu::kScanBlockSize * gpu::kScanBlockSize * gpu::kScanBlockSize;

uint32_t ceil_div(uint32_t a, uint32_t b) { return (a + b - 1U) / b; }

std::span<const uint32_t> p2g_shader_for(const SimParams& params) {
  switch (params.strategy) {
    case Strategy::GLink:
      return shaders::p2g_comp;
    case Strategy::GCoop:
      return p2g_gcoop_shader(params.coop_width);
    case Strategy::SAtom:
      return shaders::p2g_satom_comp;
    case Strategy::GCser:
      return shaders::p2g_gcser_comp;
    case Strategy::SAtomFx:
      return params.fx_subgroup ? shaders::p2g_satom_fx_comp
                                : shaders::p2g_satom_fx_direct_comp;
  }
  throw std::invalid_argument("GpuSimulator: unknown P2G strategy");
}

// G-coop and G-cser read contiguous bins (count/scan/fill).
bool uses_bins(Strategy strategy) {
  return strategy == Strategy::GCoop || strategy == Strategy::GCser;
}

std::array<BindingDesc, 16> bindings(
    const Buffer& uniforms, const Buffer& x, const Buffer& v, const Buffer& F,
    const Buffer& C, const Buffer& grid, const Buffer& affine,
    const Buffer& bin_head, const Buffer& bin_next, const Buffer& counters,
    const Buffer& bin_count, const Buffer& bin_offset, const Buffer& bin_cursor,
    const Buffer& bin_indices, const Buffer& bin_scan_l1,
    const Buffer& bin_scan_l2) {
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
      {.binding = gpu::kBindBinCount,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &bin_count},
      {.binding = gpu::kBindBinOffset,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &bin_offset},
      {.binding = gpu::kBindBinCursor,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &bin_cursor},
      {.binding = gpu::kBindBinIndices,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &bin_indices},
      {.binding = gpu::kBindBinScanL1,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &bin_scan_l1},
      {.binding = gpu::kBindBinScanL2,
       .type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
       .buffer = &bin_scan_l2},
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

std::span<const uint32_t> p2g_gcoop_shader(uint32_t width) {
  switch (width) {
    case 8:
      return shaders::p2g_gcoop_w8_comp;
    case 16:
      return shaders::p2g_gcoop_w16_comp;
    case 32:
      return shaders::p2g_gcoop_w32_comp;
    case 64:
      return shaders::p2g_gcoop_w64_comp;
    case 128:
      return shaders::p2g_gcoop_w128_comp;
    default:
      throw std::invalid_argument(std::format(
          "p2g_gcoop_shader: coop_width {} is not 8, 16, 32, 64 or 128",
          width));
  }
}

ScanPlan make_scan_plan(uint32_t count) {
  if (count == 0 || count > kMaxScanElements) {
    throw std::invalid_argument(
        std::format("make_scan_plan: element count {} outside [1, {}]", count,
                    kMaxScanElements));
  }
  const uint32_t l0 = ceil_div(count, gpu::kScanBlockSize);
  if (l0 == 1U) {
    return {.level0_blocks = l0, .num_levels = 1};
  }
  const uint32_t l1 = ceil_div(l0, gpu::kScanBlockSize);
  if (l1 == 1U) {
    return {.level0_blocks = l0, .level1_blocks = l1, .num_levels = 2};
  }
  const uint32_t l2 = ceil_div(l1, gpu::kScanBlockSize);
  return {.level0_blocks = l0,
          .level1_blocks = l1,
          .level2_blocks = l2,
          .num_levels = 3};
}

uint32_t find_bin_for_item(std::span<const uint32_t> prefix, uint32_t k) {
  if (prefix.empty()) {
    throw std::invalid_argument("find_bin_for_item: empty prefix");
  }
  uint32_t lo = 0;
  auto hi = static_cast<uint32_t>(prefix.size());
  while (lo + 1U < hi) {
    const uint32_t mid = (lo + hi) >> 1U;
    if (prefix[mid] <= k) {
      lo = mid;
    } else {
      hi = mid;
    }
  }
  return lo;
}

GpuSimulator::GCoopPipelines::GCoopPipelines(GpuContext& context,
                                             VkDescriptorSetLayout set_layout)
    : bins_clear(context, shaders::bins_clear_comp, set_layout,
                 sizeof(gpu::SimPush)),
      bins_count(context, shaders::bins_count_comp, set_layout,
                 sizeof(gpu::SimPush)),
      bins_scan_block(context, shaders::bins_scan_block_comp, set_layout,
                      sizeof(gpu::SimPush)),
      bins_scan_add(context, shaders::bins_scan_add_comp, set_layout,
                    sizeof(gpu::SimPush)),
      bins_fill(context, shaders::bins_fill_comp, set_layout,
                sizeof(gpu::SimPush)) {}

GpuSimulator::GpuSimulator(GpuContext& context, const SimParams& params,
                           uint32_t num_particles, ScanPlan scan_plan)
    : params_(params),
      derived_(derive(params)),
      num_particles_(num_particles),
      scan_plan_(scan_plan),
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
      // Own VkDeviceMemory on NVIDIA: suballocated in a small VMA block, p2g
      // and g2p ran ~2x slower on an RTX 3050 (docs/methods/gpu-memory.md).
      grid_(Buffer::device_local(
          context,
          kVec4 * VkDeviceSize{derived_.num_grids} * derived_.nodes_per_grid,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT, context.dedicated_grid())),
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
      bin_count_(Buffer::device_local(
          context,
          uses_bins(params.strategy)
              ? sizeof(uint32_t) * VkDeviceSize{derived_.num_grids} *
                    derived_.nodes_per_grid
              : kPlaceholderBytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      bin_offset_(Buffer::device_local(
          context,
          uses_bins(params.strategy)
              ? sizeof(uint32_t) * VkDeviceSize{derived_.num_grids} *
                    derived_.nodes_per_grid
              : kPlaceholderBytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      bin_cursor_(Buffer::device_local(
          context,
          uses_bins(params.strategy)
              ? sizeof(uint32_t) * VkDeviceSize{derived_.num_grids} *
                    derived_.nodes_per_grid
              : kPlaceholderBytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      bin_indices_(Buffer::device_local(
          context,
          uses_bins(params.strategy)
              ? sizeof(uint32_t) * VkDeviceSize{derived_.num_grids} *
                    num_particles
              : kPlaceholderBytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      bin_scan_l1_(Buffer::device_local(
          context,
          uses_bins(params.strategy)
              ? sizeof(uint32_t) *
                    std::max<uint32_t>(scan_plan_.level0_blocks, 1U)
              : kPlaceholderBytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      bin_scan_l2_(Buffer::device_local(
          context,
          uses_bins(params.strategy)
              ? sizeof(uint32_t) *
                    std::max<uint32_t>(scan_plan_.level1_blocks, 1U)
              : kPlaceholderBytes,
          VK_BUFFER_USAGE_STORAGE_BUFFER_BIT)),
      set_(context,
           bindings(uniforms_, x_, v_, F_, C_, grid_, affine_, bin_head_,
                    bin_next_, counters_, bin_count_, bin_offset_, bin_cursor_,
                    bin_indices_, bin_scan_l1_, bin_scan_l2_)),
      clear_grid_(context, shaders::clear_grid_comp, set_.layout(),
                  sizeof(gpu::SimPush)),
      material_(context, shaders::material_comp, set_.layout(),
                sizeof(gpu::SimPush)),
      p2g_(context, p2g_shader_for(params), set_.layout(),
           sizeof(gpu::SimPush)),
      grid_update_(context, shaders::grid_update_comp, set_.layout(),
                   sizeof(gpu::SimPush)),
      g2p_(context, shaders::g2p_comp, set_.layout(), sizeof(gpu::SimPush)) {
  if (uses_bins(params_.strategy)) {
    gcoop_.emplace(context, set_.layout());
  }
  gpu_memory_bytes_ = uniforms_.size() + x_.size() + v_.size() + F_.size() +
                      C_.size() + affine_.size() + grid_.size() +
                      bin_head_.size() + bin_next_.size() + counters_.size() +
                      bin_count_.size() + bin_offset_.size() +
                      bin_cursor_.size() + bin_indices_.size() +
                      bin_scan_l1_.size() + bin_scan_l2_.size();
  const gpu::SimUniforms uniforms =
      make_uniforms(params_, derived_, num_particles_);
  one_shot_.upload(uniforms_, std::as_bytes(std::span(&uniforms, size_t{1})));
}

GpuSimulator::~GpuSimulator() = default;

std::unique_ptr<GpuSimulator> GpuSimulator::create(
    GpuContext& context, const SimParams& params,
    const ParticleState& initial) {
  if (params.strategy == Strategy::SAtom && !context.float32_atomic_add()) {
    throw std::runtime_error(std::format(
        "GpuSimulator: Strategy::SAtom requires VK_EXT_shader_atomic_float "
        "(shaderBufferFloat32AtomicAdd), which is not supported on '{}'",
        context.device_name()));
  }
  if (params.strategy == Strategy::SAtomFx && params.fx_subgroup &&
      !context.subgroup_merge()) {
    throw std::runtime_error(std::format(
        "GpuSimulator: S-atom-fx subgroup merge needs subgroup ballot, "
        "arithmetic and shuffle-relative operations in compute shaders, "
        "which '{}' lacks (use --fx-no-subgroup)",
        context.device_name()));
  }
  if (params.strategy == Strategy::SAtomFx &&
      !valid_fx_scale_log2(params.fx_scale_log2)) {
    throw std::invalid_argument(
        std::format("GpuSimulator: fx_scale_log2 {} is outside [8, 28]",
                    params.fx_scale_log2));
  }
  const uint32_t count = checked_count(initial);
  const Derived derived = derive(params);
  // Checked before anything is allocated.
  check_dispatch(count, context.max_compute_groups_x(), "particles");
  check_dispatch(derived.nodes_per_grid, context.max_compute_groups_x(),
                 "grid nodes");
  if (params.strategy == Strategy::GCoop &&
      !valid_coop_width(params.coop_width)) {
    throw std::invalid_argument(std::format(
        "GpuSimulator: coop_width {} is not a power of two in [8, 128]",
        params.coop_width));
  }
  ScanPlan scan_plan{};
  if (uses_bins(params.strategy)) {
    scan_plan = make_scan_plan(derived.nodes_per_grid);
    check_dispatch(derived.num_grids * derived.nodes_per_grid,
                   context.max_compute_groups_x(), "bin clear");
    const auto max_groups = context.max_compute_groups();
    for (size_t axis = 0; axis < 3; ++axis) {
      // Fused G-coop p2g stacks the grids along z.
      const uint32_t groups = axis == 2 && params.fuse_grids
                                  ? derived.nodes_per_axis * derived.num_grids
                                  : derived.nodes_per_axis;
      if (groups > max_groups[axis]) {
        throw std::invalid_argument(
            std::format("p2g_gcoop grid axis {}: {} nodes exceed device "
                        "maxComputeWorkGroupCount[{}] = {}",
                        axis, groups, axis, max_groups[axis]));
      }
    }
  }
  std::unique_ptr<GpuSimulator> sim(
      new GpuSimulator(context, params, count, scan_plan));
  sim->upload(initial);
  return sim;
}

void GpuSimulator::record(VkCommandBuffer cmd, GpuTimer* timer,
                          uint32_t substeps) const {
  const uint32_t particle_groups = groups_for(num_particles_);
  const uint32_t node_groups = groups_for(derived_.nodes_per_grid);
  const VkDescriptorSet set = set_.set();

  const auto pass = [&](std::string_view name, const ComputePipeline& pipeline,
                        const gpu::SimPush& push, uint32_t groups_x,
                        uint32_t groups_y = 1, uint32_t groups_z = 1) {
    // Covers the previous pass, and the previous submission at the start.
    compute_to_compute(cmd);
    const uint32_t scope = timer != nullptr ? timer->begin(cmd, name) : 0;
    pipeline.dispatch(cmd, set, &push, groups_x, groups_y, groups_z);
    if (timer != nullptr) {
      timer->end(cmd, scope);
    }
  };

  // One dispatch per grid, or one over every grid (gl_WorkGroupID.y adds the
  // grid index in the shader) with fused grid dispatch.
  const uint32_t num_grids = derived_.num_grids;
  const bool fuse = params_.fuse_grids && num_grids > 1U;
  const auto per_grid = [&](std::string_view name,
                            const ComputePipeline& pipeline, uint32_t s,
                            uint32_t groups_x) {
    if (fuse) {
      pass(name, pipeline, {.grid = 0, .substep = s}, groups_x, num_grids);
      return;
    }
    for (uint32_t g = 0; g < num_grids; ++g) {
      pass(name, pipeline, {.grid = g, .substep = s}, groups_x);
    }
  };

  for (uint32_t s = 0; s < substeps; ++s) {
    per_grid("clear_grid", clear_grid_, s, node_groups);
    pass("material", material_, {.grid = 0, .substep = s}, particle_groups);

    if (params_.strategy == Strategy::GLink) {
      per_grid("p2g", p2g_, s, node_groups);
    } else if (uses_bins(params_.strategy) && gcoop_.has_value()) {
      const GCoopPipelines& gc = *gcoop_;
      pass("bins_clear", gc.bins_clear, {.grid = 0, .substep = s},
           groups_for(derived_.num_grids * derived_.nodes_per_grid));
      pass("bins_count", gc.bins_count, {.grid = 0, .substep = s},
           particle_groups);
      {
        const uint32_t scope =
            timer != nullptr ? timer->begin(cmd, "bins_scan") : 0;
        for (uint32_t g = 0; g < derived_.num_grids; ++g) {
          const gpu::SimPush p0{.grid = g, .substep = 0};
          const gpu::SimPush p1{.grid = g, .substep = 1};
          const gpu::SimPush p2{.grid = g, .substep = 2};
          compute_to_compute(cmd);
          gc.bins_scan_block.dispatch(cmd, set, &p0, scan_plan_.level0_blocks);
          if (scan_plan_.num_levels >= 2U) {
            compute_to_compute(cmd);
            gc.bins_scan_block.dispatch(cmd, set, &p1,
                                        scan_plan_.level1_blocks);
            if (scan_plan_.num_levels == 3U) {
              compute_to_compute(cmd);
              gc.bins_scan_block.dispatch(cmd, set, &p2,
                                          scan_plan_.level2_blocks);
              compute_to_compute(cmd);
              gc.bins_scan_add.dispatch(cmd, set, &p1,
                                        scan_plan_.level1_blocks);
            }
            compute_to_compute(cmd);
            gc.bins_scan_add.dispatch(cmd, set, &p0, scan_plan_.level0_blocks);
          }
        }
        if (timer != nullptr) {
          timer->end(cmd, scope);
        }
      }
      pass("bins_fill", gc.bins_fill, {.grid = 0, .substep = s},
           particle_groups);
      const uint32_t na = derived_.nodes_per_axis;
      if (params_.strategy != Strategy::GCoop) {
        per_grid("p2g", p2g_, s, node_groups);
      } else if (fuse) {
        pass("p2g", p2g_, {.grid = 0, .substep = s}, na, na, na * num_grids);
      } else {
        for (uint32_t g = 0; g < num_grids; ++g) {
          pass("p2g", p2g_, {.grid = g, .substep = s}, na, na, na);
        }
      }
    } else {
      pass("p2g", p2g_, {.grid = 0, .substep = s}, particle_groups);
    }

    per_grid("grid_update", grid_update_, s, node_groups);
    pass("g2p", g2p_, {.grid = 0, .substep = s}, particle_groups);
  }
}

void GpuSimulator::advance_counters(uint32_t substeps) {
  step_ += substeps;
  time_ = time_base_ + (static_cast<double>(step_ - step_base_) * derived_.dt);
}

void GpuSimulator::set_live_params(const SimParams& params) {
  if (params.cells != params_.cells || params.ppc != params_.ppc ||
      params.domain != params_.domain || params.kernel != params_.kernel ||
      params.strategy != params_.strategy ||
      params.coop_width != params_.coop_width ||
      params.fuse_grids != params_.fuse_grids ||
      params.pin_x != params_.pin_x) {
    throw std::invalid_argument(
        "GpuSimulator::set_live_params: only material and time-step "
        "parameters can change without a rebuild");
  }
  const Derived derived = derive(params);  // throws on invalid material
  step_base_ = step_;
  time_base_ = time_;
  params_ = params;
  derived_ = derived;
  const gpu::SimUniforms uniforms =
      make_uniforms(params_, derived_, num_particles_);
  one_shot_.upload(uniforms_, std::as_bytes(std::span(&uniforms, size_t{1})));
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
  step_base_ = 0;
  time_base_ = 0.0;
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
  return {.invalid_j = raw[gpu::kCounterInvalidJ],
          .clamps = raw[gpu::kCounterClamps],
          .fx_overflow = raw[gpu::kCounterFxOverflow]};
}

}  // namespace ckmpm
