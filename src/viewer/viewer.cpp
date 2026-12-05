#include "viewer/viewer.hpp"

#include "gpu/barrier.hpp"
#include "gpu/context.hpp"
#include "gpu/timer.hpp"
#include "sim/gpu_simulator.hpp"
#include "sim/particles.hpp"
#include "sim/scene.hpp"
#include "viewer/imgui_layer.hpp"
#include "viewer/point_renderer.hpp"
#include "viewer/swapchain.hpp"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/mat4x4.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <format>
#include <memory>
#include <optional>
#include <print>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace ckmpm {

namespace {

constexpr uint32_t kFramesInFlight = 2;
// Simulation substeps per rendered frame (spec section 9: fixed 8).
constexpr uint32_t kSubstepsPerFrame = 8;
// Simulation scopes plus "points" and "imgui".
constexpr uint32_t kMaxTimerScopes =
    (kSubstepsPerFrame * GpuSimulator::kMaxScopesPerSubstep) + 2;
constexpr int kInitialWidth = 1280;
constexpr int kInitialHeight = 720;
constexpr double kSmoothing =
    0.05;  // exponential moving average weight of the newest sample

void check(VkResult r, const char* what) {
  if (r != VK_SUCCESS) {
    throw std::runtime_error(
        std::format("{} failed ({})", what, vk_result_name(r)));
  }
}

// --- SDL lifetime ------------------------------------------------------------

struct SdlVideo {
  bool ok = SDL_Init(SDL_INIT_VIDEO);
  ~SdlVideo() { SDL_Quit(); }
  SdlVideo() = default;
  SdlVideo(const SdlVideo&) = delete;
  SdlVideo& operator=(const SdlVideo&) = delete;
};

struct WindowDeleter {
  void operator()(SDL_Window* w) const { SDL_DestroyWindow(w); }
};
using WindowPtr = std::unique_ptr<SDL_Window, WindowDeleter>;

// --- per-frame-in-flight resources
// ---------------------------------------------

struct Frame {
  VkCommandPool pool = VK_NULL_HANDLE;
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkFence fence = VK_NULL_HANDLE;  // signalled when this frame's submit is done
  VkSemaphore image_available = VK_NULL_HANDLE;  // acquire -> submit
  std::unique_ptr<GpuTimer> timer;  // resolved after `fence` signals: no stall
  bool timer_pending = false;       // submitted scopes not yet resolved
};

class FrameRing {
 public:
  explicit FrameRing(GpuContext& ctx) : device_(ctx.device()) {
    for (Frame& f : frames_) {
      VkCommandPoolCreateInfo pool_info{};
      pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
      pool_info.flags = VK_COMMAND_POOL_CREATE_TRANSIENT_BIT;
      pool_info.queueFamilyIndex = ctx.queue_family();
      check(vkCreateCommandPool(device_, &pool_info, nullptr, &f.pool),
            "vkCreateCommandPool");
      VkCommandBufferAllocateInfo cmd_info{};
      cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
      cmd_info.commandPool = f.pool;
      cmd_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
      cmd_info.commandBufferCount = 1;
      check(vkAllocateCommandBuffers(device_, &cmd_info, &f.cmd),
            "vkAllocateCommandBuffers");
      VkFenceCreateInfo fence_info{};
      fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
      fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
      check(vkCreateFence(device_, &fence_info, nullptr, &f.fence),
            "vkCreateFence");
      VkSemaphoreCreateInfo semaphore_info{};
      semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
      check(vkCreateSemaphore(device_, &semaphore_info, nullptr,
                              &f.image_available),
            "vkCreateSemaphore");
      f.timer = std::make_unique<GpuTimer>(ctx, kMaxTimerScopes);
    }
  }
  ~FrameRing() {
    for (Frame& f : frames_) {
      f.timer.reset();
      vkDestroySemaphore(device_, f.image_available, nullptr);
      vkDestroyFence(device_, f.fence, nullptr);
      vkDestroyCommandPool(device_, f.pool, nullptr);
    }
  }
  FrameRing(const FrameRing&) = delete;
  FrameRing& operator=(const FrameRing&) = delete;

  Frame& operator[](uint32_t i) { return frames_[i]; }

 private:
  VkDevice device_;
  std::array<Frame, kFramesInFlight> frames_{};
};

// Declared after every GPU resource, so it runs first on scope exit (also on
// exceptions).
struct DeviceIdleGuard {
  VkDevice device;
  explicit DeviceIdleGuard(VkDevice d) : device(d) {}
  ~DeviceIdleGuard() { vkDeviceWaitIdle(device); }
  DeviceIdleGuard(const DeviceIdleGuard&) = delete;
  DeviceIdleGuard& operator=(const DeviceIdleGuard&) = delete;
};

// --- statistics
// ----------------------------------------------------------------

struct GpuStat {
  std::string name;
  double last_ms = 0.0;
  double avg_ms = 0.0;
  double sum_ms = 0.0;
  uint64_t samples = 0;
};

class Stats {
 public:
  void add_cpu_frame(double ms) {
    cpu_avg_ms_ = cpu_samples_ == 0
                      ? ms
                      : cpu_avg_ms_ + (kSmoothing * (ms - cpu_avg_ms_));
    cpu_sum_ms_ += ms;
    ++cpu_samples_;
  }
  // One frame's scopes; scopes with the same name (one per substep or grid)
  // are summed first, so each stat is a per-frame total.
  void add_gpu(const std::vector<TimedScope>& frame_scopes) {
    std::vector<TimedScope> scopes;
    for (const auto& s : frame_scopes) {
      auto it = std::ranges::find(scopes, s.name, &TimedScope::name);
      if (it == scopes.end()) {
        scopes.push_back(s);
      } else {
        it->ms += s.ms;
      }
    }
    for (const auto& s : scopes) {
      GpuStat* stat = nullptr;
      for (auto& g : gpu_) {
        if (g.name == s.name) {
          stat = &g;
        }
      }
      if (stat == nullptr) {
        stat = &gpu_.emplace_back(GpuStat{.name = s.name,
                                          .last_ms = s.ms,
                                          .avg_ms = s.ms,
                                          .sum_ms = 0.0,
                                          .samples = 0});
      }
      stat->last_ms = s.ms;
      stat->avg_ms += kSmoothing * (s.ms - stat->avg_ms);
      stat->sum_ms += s.ms;
      ++stat->samples;
    }
  }
  [[nodiscard]] double cpu_avg_ms() const { return cpu_avg_ms_; }
  [[nodiscard]] double cpu_mean_ms() const {
    return cpu_samples_ == 0 ? 0.0
                             : cpu_sum_ms_ / static_cast<double>(cpu_samples_);
  }
  [[nodiscard]] const std::vector<GpuStat>& gpu() const { return gpu_; }

 private:
  double cpu_avg_ms_ = 0.0;
  double cpu_sum_ms_ = 0.0;
  uint64_t cpu_samples_ = 0;
  std::vector<GpuStat> gpu_;
};

// --- unattended window exercise (--exercise-window)
// ----------------------------

enum class WindowAction : std::uint8_t {
  Resize800x600,
  Resize1600x900,
  Maximize,
  Restore,
  Minimize,
  Hide,
  Show,
  Resize1280x720,
  PresentMailbox,  // like picking the mode in the panel
  PresentImmediate,
  PresentFifo
};

struct ExerciseStep {
  uint64_t at_iteration;  // loop iterations, counted also while minimized
  WindowAction action;
};

constexpr std::array kExercise = {
    ExerciseStep{.at_iteration = 30, .action = WindowAction::Resize800x600},
    ExerciseStep{.at_iteration = 60, .action = WindowAction::Resize1600x900},
    ExerciseStep{.at_iteration = 90, .action = WindowAction::Maximize},
    ExerciseStep{.at_iteration = 120, .action = WindowAction::Restore},
    ExerciseStep{.at_iteration = 150, .action = WindowAction::Minimize},
    ExerciseStep{.at_iteration = 180, .action = WindowAction::Restore},
    // Tiling Wayland compositors ignore minimize; hiding takes the same
    // skip-render path.
    ExerciseStep{.at_iteration = 210, .action = WindowAction::Hide},
    ExerciseStep{.at_iteration = 240, .action = WindowAction::Show},
    ExerciseStep{.at_iteration = 270, .action = WindowAction::Resize1280x720},
    ExerciseStep{.at_iteration = 290, .action = WindowAction::PresentMailbox},
    ExerciseStep{.at_iteration = 310, .action = WindowAction::PresentImmediate},
    ExerciseStep{.at_iteration = 330, .action = WindowAction::PresentFifo},
};
constexpr uint64_t kExerciseEnd = 350;  // a few frames after the last step

const char* action_name(WindowAction a) {
  switch (a) {
    case WindowAction::Resize800x600:
      return "SDL_SetWindowSize(800, 600)";
    case WindowAction::Resize1600x900:
      return "SDL_SetWindowSize(1600, 900)";
    case WindowAction::Maximize:
      return "SDL_MaximizeWindow";
    case WindowAction::Restore:
      return "SDL_RestoreWindow";
    case WindowAction::Minimize:
      return "SDL_MinimizeWindow";
    case WindowAction::Hide:
      return "SDL_HideWindow";
    case WindowAction::Show:
      return "SDL_ShowWindow";
    case WindowAction::Resize1280x720:
      return "SDL_SetWindowSize(1280, 720)";
    case WindowAction::PresentMailbox:
      return "present mode MAILBOX";
    case WindowAction::PresentImmediate:
      return "present mode IMMEDIATE";
    case WindowAction::PresentFifo:
      return "present mode FIFO";
  }
  return "?";
}

void apply(SDL_Window* window, WindowAction a) {
  switch (a) {
    case WindowAction::Resize800x600:
      SDL_SetWindowSize(window, 800, 600);
      break;
    case WindowAction::Resize1600x900:
      SDL_SetWindowSize(window, 1600, 900);
      break;
    case WindowAction::Maximize:
      SDL_MaximizeWindow(window);
      break;
    case WindowAction::Restore:
      SDL_RestoreWindow(window);
      break;
    case WindowAction::Minimize:
      SDL_MinimizeWindow(window);
      break;
    case WindowAction::Hide:
      SDL_HideWindow(window);
      break;
    case WindowAction::Show:
      SDL_ShowWindow(window);
      break;
    case WindowAction::Resize1280x720:
      SDL_SetWindowSize(window, 1280, 720);
      break;
    case WindowAction::PresentMailbox:
    case WindowAction::PresentImmediate:
    case WindowAction::PresentFifo:
      break;  // handled by the frame loop
  }
}

// --- recording
// -------------------------------------------------------------------

void image_barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout old_layout,
                   VkImageLayout new_layout, VkPipelineStageFlags2 src_stage,
                   VkAccessFlags2 src_access, VkPipelineStageFlags2 dst_stage,
                   VkAccessFlags2 dst_access) {
  VkImageMemoryBarrier2 barrier{};
  barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
  barrier.srcStageMask = src_stage;
  barrier.srcAccessMask = src_access;
  barrier.dstStageMask = dst_stage;
  barrier.dstAccessMask = dst_access;
  barrier.oldLayout = old_layout;
  barrier.newLayout = new_layout;
  barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
  barrier.image = image;
  barrier.subresourceRange = {.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                              .baseMipLevel = 0,
                              .levelCount = 1,
                              .baseArrayLayer = 0,
                              .layerCount = 1};
  VkDependencyInfo dep{};
  dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
  dep.imageMemoryBarrierCount = 1;
  dep.pImageMemoryBarriers = &barrier;
  vkCmdPipelineBarrier2(cmd, &dep);
}

void begin_rendering(VkCommandBuffer cmd, VkImageView view, VkExtent2D extent,
                     VkAttachmentLoadOp load_op) {
  VkRenderingAttachmentInfo color{};
  color.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO;
  color.imageView = view;
  color.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
  color.loadOp = load_op;
  color.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
  color.clearValue.color = {{0.08F, 0.09F, 0.11F, 1.0F}};
  VkRenderingInfo info{};
  info.sType = VK_STRUCTURE_TYPE_RENDERING_INFO;
  info.renderArea = {.offset = {.x = 0, .y = 0}, .extent = extent};
  info.layerCount = 1;
  info.colorAttachmentCount = 1;
  info.pColorAttachments = &color;
  vkCmdBeginRendering(cmd, &info);
}

// What the frame draws and whether it advances the simulation.
struct SimView {
  const GpuSimulator* sim;
  const PointRenderer* points;
  bool step;  // record kSubstepsPerFrame substeps this frame
  glm::mat4 view_proj;
  glm::vec3 box_lo;
  glm::vec3 box_hi;
};

// Orbit camera around the domain centre (0.5, 0.5, 0.5) * L: left-drag to
// rotate, mouse wheel to zoom, Vulkan clip space (y down, z in [0, 1]).
struct OrbitCamera {
  static constexpr float kDefaultYaw = 0.45F;      // rad (~26 deg)
  static constexpr float kDefaultPitch = 0.30F;    // rad (~17 deg)
  static constexpr float kDefaultDistance = 1.9F;  // in units of domain
  static constexpr float kMinPitch = -1.48F;       // ~-85 deg
  static constexpr float kMaxPitch = 1.48F;        // ~+85 deg
  static constexpr float kMinDistance = 0.35F;
  static constexpr float kMaxDistance = 6.0F;
  static constexpr float kRotateSpeed = 0.006F;  // rad / pixel
  static constexpr float kZoomFactor = 0.9F;     // per wheel notch

  float yaw = kDefaultYaw;
  float pitch = kDefaultPitch;
  float distance = kDefaultDistance;
  bool dragging = false;

  void reset() {
    yaw = kDefaultYaw;
    pitch = kDefaultPitch;
    distance = kDefaultDistance;
  }

  void orbit(float dx, float dy) {
    yaw -= dx * kRotateSpeed;
    pitch = std::clamp(pitch + (dy * kRotateSpeed), kMinPitch, kMaxPitch);
  }

  void zoom(float wheel_y) {
    distance = std::clamp(distance * std::pow(kZoomFactor, wheel_y),
                          kMinDistance, kMaxDistance);
  }

  [[nodiscard]] glm::mat4 view_proj(double domain, VkExtent2D extent) const {
    const auto l = static_cast<float>(domain);
    const glm::vec3 target = glm::vec3(0.5F) * l;
    const float cp = std::cos(pitch);
    const glm::vec3 offset(std::sin(yaw) * cp, std::sin(pitch),
                           std::cos(yaw) * cp);
    const glm::vec3 eye = target + (offset * (distance * l));
    const glm::mat4 view =
        glm::lookAt(eye, target, glm::vec3(0.0F, 1.0F, 0.0F));
    const float aspect =
        static_cast<float>(extent.width) / static_cast<float>(extent.height);
    glm::mat4 proj = glm::perspectiveRH_ZO(glm::radians(45.0F), aspect,
                                           0.01F * l, 20.0F * l);
    proj[1][1] *= -1.0F;
    return proj * view;
  }
};

// Records one frame: the simulation substeps (unless paused), the particles
// (with the clear) and ImGui, each pass in its own timer scope.
void record_frame(VkDevice device, Frame& frame, const Swapchain& swapchain,
                  uint32_t image_index, ImGuiLayer& imgui,
                  const SimView& view) {
  VkCommandBuffer cmd = frame.cmd;
  GpuTimer& timer = *frame.timer;
  const VkImage image = swapchain.image(image_index);
  const VkImageView image_view = swapchain.view(image_index);
  const VkExtent2D extent = swapchain.extent();

  check(vkResetCommandPool(device, frame.pool, 0), "vkResetCommandPool");
  VkCommandBufferBeginInfo begin_info{};
  begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
  begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
  check(vkBeginCommandBuffer(cmd, &begin_info), "vkBeginCommandBuffer");
  timer.reset(cmd);

  if (view.step) {
    // The previous frame's vertex shader may still read the positions this
    // frame's g2p overwrites (frames in flight): execution dependency only.
    memory_barrier(cmd, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_NONE,
                   VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE);
    view.sim->record(cmd, &timer, kSubstepsPerFrame);
    compute_to_vertex(cmd);
  }

  // The acquire semaphore is waited at COLOR_ATTACHMENT_OUTPUT, so the layout
  // transition chains after it on that stage.
  image_barrier(cmd, image, VK_IMAGE_LAYOUT_UNDEFINED,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_NONE,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

  const uint32_t points_scope = timer.begin(cmd, "points");
  begin_rendering(cmd, image_view, extent, VK_ATTACHMENT_LOAD_OP_CLEAR);
  view.points->record(cmd, view.sim->num_particles(), view.view_proj, extent,
                      view.box_lo, view.box_hi);
  vkCmdEndRendering(cmd);
  timer.end(cmd, points_scope);

  image_barrier(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT |
                    VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);

  const uint32_t imgui_scope = timer.begin(cmd, "imgui");
  begin_rendering(cmd, image_view, extent, VK_ATTACHMENT_LOAD_OP_LOAD);
  imgui.record(cmd);
  vkCmdEndRendering(cmd);
  timer.end(cmd, imgui_scope);

  // Present waits on the submit's signal semaphore, which covers ALL_COMMANDS.
  image_barrier(cmd, image, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_IMAGE_LAYOUT_PRESENT_SRC_KHR,
                VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT,
                VK_PIPELINE_STAGE_2_NONE, VK_ACCESS_2_NONE);
  check(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
}

// Simulation controls shown in the panel.
struct SimControls {
  bool paused = false;
  bool reset = false;         // set by the Reset button, consumed by the loop
  bool reset_camera = false;  // set by the Reset camera button
  std::string scene;          // requested scene name
  Kernel kernel = Kernel::Quadratic;
};

const char* kernel_label(Kernel k) {
  return k == Kernel::Compact ? "ck (compact, 2 grids)" : "q (quadratic)";
}

void build_sim_panel(const GpuSimulator& sim, const Stats& stats,
                     SimControls& controls) {
  const SimParams& p = sim.params();
  if (ImGui::BeginCombo("Scene", controls.scene.c_str())) {
    for (const std::string_view name : scene_names()) {
      const std::string label(name);
      const bool selected = controls.scene == name;
      if (ImGui::Selectable(label.c_str(), selected)) {
        controls.scene = label;
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  if (ImGui::BeginCombo("Kernel", kernel_label(controls.kernel))) {
    for (const Kernel k : {Kernel::Quadratic, Kernel::Compact}) {
      const bool selected = controls.kernel == k;
      if (ImGui::Selectable(kernel_label(k), selected)) {
        controls.kernel = k;
      }
      if (selected) {
        ImGui::SetItemDefaultFocus();
      }
    }
    ImGui::EndCombo();
  }
  if (placeholder_physics(p.kernel)) {
    ImGui::TextDisabled("Physics: placeholder passes");
  }
  ImGui::Text("Particles: %u, grid %u^3, dt %.3g s", sim.num_particles(),
              p.cells, sim.derived().dt);
  // Simulated time per frame over the frame interval.
  const double frame_ms = stats.cpu_avg_ms();
  const double sim_ms = kSubstepsPerFrame * sim.derived().dt * 1000.0;
  ImGui::Text("Substeps/frame: %u, sim time / real time: %.3f",
              kSubstepsPerFrame,
              controls.paused || frame_ms <= 0.0 ? 0.0 : sim_ms / frame_ms);
  ImGui::Checkbox("Pause", &controls.paused);
  ImGui::SameLine();
  if (ImGui::Button("Reset")) {
    controls.reset = true;
  }
  ImGui::SameLine();
  if (ImGui::Button("Reset camera")) {
    controls.reset_camera = true;
  }
}

void build_panel(const GpuContext& ctx, const Swapchain& swapchain,
                 const Stats& stats, VkPresentModeKHR& requested_mode,
                 const GpuSimulator& sim, SimControls& controls) {
  ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
  ImGui::Begin("ckmpm");
  ImGui::Text("Device: %s", ctx.device_name().c_str());
  ImGui::Text("Driver: %s", ctx.driver_info().c_str());
  ImGui::Text("Validation: %s (%u errors)",
              ctx.validation_enabled() ? "on" : "off",
              ctx.validation_error_count());
  ImGui::Separator();
  build_sim_panel(sim, stats, controls);
  ImGui::Separator();
  const double cpu_ms = stats.cpu_avg_ms();
  // Includes vsync / present waits, so with FIFO this is the display refresh
  // interval.
  ImGui::Text("Frame interval (ms): %.3f  (%.0f fps)", cpu_ms,
              cpu_ms > 0.0 ? 1000.0 / cpu_ms : 0.0);
  if (ImGui::BeginTable("gpu", 3, ImGuiTableFlags_SizingFixedFit)) {
    ImGui::TableSetupColumn("GPU scope");
    ImGui::TableSetupColumn("avg ms");
    ImGui::TableSetupColumn("last ms");
    ImGui::TableHeadersRow();
    for (const auto& g : stats.gpu()) {
      ImGui::TableNextRow();
      ImGui::TableNextColumn();
      ImGui::TextUnformatted(g.name.c_str());
      ImGui::TableNextColumn();
      ImGui::Text("%.4f", g.avg_ms);
      ImGui::TableNextColumn();
      ImGui::Text("%.4f", g.last_ms);
    }
    ImGui::EndTable();
  }
  ImGui::Separator();
  const VkExtent2D e = swapchain.extent();
  ImGui::Text("Swapchain: %ux%u, %u images", e.width, e.height,
              swapchain.image_count());
  if (ImGui::BeginCombo("Present mode", present_mode_name(requested_mode))) {
    for (const VkPresentModeKHR mode : swapchain.supported_present_modes()) {
      if (ImGui::Selectable(present_mode_name(mode), mode == requested_mode)) {
        requested_mode = mode;
      }
    }
    ImGui::EndCombo();
  }
  ImGui::TextDisabled("FIFO = vsync; MAILBOX / IMMEDIATE = unthrottled timing");
  ImGui::End();
}

struct WindowPixels {
  uint32_t width = 0;
  uint32_t height = 0;
  bool operator==(const WindowPixels&) const = default;
};

WindowPixels window_pixels(SDL_Window* window) {
  int w = 0;
  int h = 0;
  if (!SDL_GetWindowSizeInPixels(window, &w, &h) || w <= 0 || h <= 0) {
    return {};
  }
  return {.width = static_cast<uint32_t>(w),
          .height = static_cast<uint32_t>(h)};
}

int run_loop(const Options& options, GpuContext& ctx, SDL_Window* window) {
  const bool verbose = options.frames.has_value() || options.exercise_window;
  const VkDevice device = ctx.device();

  WindowPixels size = window_pixels(window);
  if (size.width == 0) {
    size = {.width = kInitialWidth, .height = kInitialHeight};
  }
  VkPresentModeKHR requested_mode = VK_PRESENT_MODE_FIFO_KHR;
  Swapchain swapchain(ctx, size.width, size.height, requested_mode);
  WindowPixels swapchain_size =
      size;  // size the swapchain was last requested for
  ImGuiLayer imgui(ctx, window, swapchain.format(), kFramesInFlight);
  FrameRing frames(ctx);
  auto make_params = [&](std::string_view scene_name, Kernel k) {
    SimParams p{};
    p.cells = options.cells;
    p.kernel = k;
    p.strategy = options.strategy;
    p.coop_width = options.coop_width;
    apply_scene_params(p, scene_name);
    return p;
  };
  std::string active_scene = options.scene;
  Kernel active_kernel = options.kernel;
  SimParams params = make_params(active_scene, active_kernel);
  ParticleState initial = make_scene(params, active_scene);
  auto sim = GpuSimulator::create(ctx, params, initial);
  auto points = std::make_unique<PointRenderer>(ctx, swapchain.format(),
                                                sim->positions());
  SimControls controls;
  controls.scene = active_scene;
  controls.kernel = active_kernel;
  OrbitCamera cam;
  const DeviceIdleGuard idle_guard{
      device};  // destroyed first: GPU idle before the rest

  auto log_swapchain = [&](const char* what) {
    if (verbose) {
      const VkExtent2D e = swapchain.extent();
      std::println(
          "swapchain ({}): {}x{} {} ({} images; window {}x{} px)", what,
          e.width, e.height, present_mode_name(swapchain.present_mode()),
          swapchain.image_count(), swapchain_size.width, swapchain_size.height);
    }
  };
  if (verbose) {
    std::println("video driver: {}", SDL_GetCurrentVideoDriver());
  }
  log_swapchain("created");

  Stats stats;
  bool running = true;
  const char* dirty_reason = nullptr;  // set when the swapchain must be rebuilt
  bool skipping = false;
  uint64_t iteration = 0;
  uint64_t rendered = 0;
  uint32_t frame_index = 0;
  std::size_t next_step = 0;
  std::optional<std::chrono::steady_clock::time_point> last_frame_start;

  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      imgui.process_event(event);
      // Resizes are detected by comparing the window's pixel size every frame
      // (Wayland never reports VK_ERROR_OUT_OF_DATE_KHR for them).
      if (event.type == SDL_EVENT_QUIT ||
          event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        running = false;
      } else if (event.type == SDL_EVENT_WINDOW_SHOWN ||
                 event.type == SDL_EVENT_WINDOW_RESTORED ||
                 event.type == SDL_EVENT_WINDOW_EXPOSED) {
        dirty_reason =
            "window shown/restored/exposed";  // fresh WSI state after the
                                              // surface was unmapped
      } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                 event.button.button == SDL_BUTTON_LEFT &&
                 !ImGui::GetIO().WantCaptureMouse) {
        cam.dragging = true;
      } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP &&
                 event.button.button == SDL_BUTTON_LEFT) {
        cam.dragging = false;
      } else if (event.type == SDL_EVENT_MOUSE_MOTION && cam.dragging) {
        cam.orbit(event.motion.xrel, event.motion.yrel);
      } else if (event.type == SDL_EVENT_MOUSE_WHEEL &&
                 !ImGui::GetIO().WantCaptureMouse) {
        cam.zoom(event.wheel.y);
      }
    }
    if (!running) {
      break;
    }

    if (options.exercise_window && next_step < kExercise.size() &&
        iteration >= kExercise[next_step].at_iteration) {
      const WindowAction action = kExercise[next_step++].action;
      std::println("exercise: iteration {}, frame {}: {}", iteration, rendered,
                   action_name(action));
      apply(window, action);
      if (action == WindowAction::PresentMailbox) {
        requested_mode =
            VK_PRESENT_MODE_MAILBOX_KHR;  // falls back to FIFO if unsupported
      } else if (action == WindowAction::PresentImmediate) {
        requested_mode = VK_PRESENT_MODE_IMMEDIATE_KHR;
      } else if (action == WindowAction::PresentFifo) {
        requested_mode = VK_PRESENT_MODE_FIFO_KHR;
      }
    }
    ++iteration;
    const bool exercise_done =
        !options.exercise_window || iteration >= kExerciseEnd;
    if (options.frames && rendered >= *options.frames && exercise_done) {
      break;
    }

    // Minimized, hidden, occluded or zero-sized: nothing to present to. On
    // Wayland SDL cannot see "minimized" but reports a compositor-suspended
    // window as OCCLUDED; a FIFO present there waits (with no timeout) for a
    // frame callback that never comes.
    const WindowPixels pixels = window_pixels(window);
    constexpr SDL_WindowFlags kNoPresent =
        SDL_WINDOW_MINIMIZED | SDL_WINDOW_HIDDEN | SDL_WINDOW_OCCLUDED;
    if ((SDL_GetWindowFlags(window) & kNoPresent) != 0 || pixels.width == 0) {
      if (verbose && !skipping) {
        std::println(
            "skipping frames (minimized, hidden, occluded or zero size), "
            "iteration {}",
            iteration);
      }
      skipping = true;
      SDL_Delay(16);
      last_frame_start.reset();
      continue;
    }
    if (skipping) {
      if (verbose) {
        std::println("rendering resumed, iteration {}", iteration);
      }
      dirty_reason =
          "rendering resumed";  // new swapchain = fresh FIFO state in the WSI
    }
    skipping = false;

    const char* reason = dirty_reason;
    if (reason == nullptr) {
      if (pixels != swapchain_size) {
        reason = "resize";
      } else if (requested_mode != swapchain.present_mode()) {
        reason = "present mode";
      }
    }
    if (reason != nullptr) {
      vkDeviceWaitIdle(device);
      swapchain.recreate(pixels.width, pixels.height, requested_mode);
      swapchain_size = pixels;
      requested_mode =
          swapchain.present_mode();  // unsupported requests fell back to FIFO
      dirty_reason = nullptr;
      log_swapchain(reason);
    }

    Frame& frame = frames[frame_index];
    check(vkWaitForFences(device, 1, &frame.fence, VK_TRUE, UINT64_MAX),
          "vkWaitForFences");
    // This frame slot's previous submission is complete: its timestamps are
    // ready.
    if (frame.timer_pending) {
      stats.add_gpu(frame.timer->resolve());
      frame.timer_pending = false;
    }

    uint32_t image_index = 0;
    const VkResult acquired = vkAcquireNextImageKHR(
        device, swapchain.handle(), UINT64_MAX, frame.image_available,
        VK_NULL_HANDLE, &image_index);
    if (acquired == VK_ERROR_OUT_OF_DATE_KHR) {
      dirty_reason = "acquire out of date";  // semaphore not signalled; the
                                             // fence is still signalled
      continue;
    }
    if (acquired != VK_SUCCESS && acquired != VK_SUBOPTIMAL_KHR) {
      check(acquired, "vkAcquireNextImageKHR");
    }

    const auto now = std::chrono::steady_clock::now();
    if (last_frame_start) {
      stats.add_cpu_frame(
          std::chrono::duration<double, std::milli>(now - *last_frame_start)
              .count());
    }
    last_frame_start = now;

    imgui.new_frame();
    build_panel(ctx, swapchain, stats, requested_mode, *sim, controls);
    imgui.end_frame();
    if (controls.reset_camera) {
      cam.reset();
      controls.reset_camera = false;
    }
    if (controls.scene != active_scene || controls.kernel != active_kernel) {
      vkDeviceWaitIdle(device);  // no frame in flight reads the old buffers
      points.reset();
      sim.reset();
      params = make_params(controls.scene, controls.kernel);
      initial = make_scene(params, controls.scene);
      sim = GpuSimulator::create(ctx, params, initial);
      points = std::make_unique<PointRenderer>(ctx, swapchain.format(),
                                               sim->positions());
      active_scene = controls.scene;
      active_kernel = controls.kernel;
      controls.reset = false;
    } else if (controls.reset) {
      vkDeviceWaitIdle(device);  // no frame in flight reads the buffers
      sim->upload(initial);
      controls.reset = false;
    }

    check(vkResetFences(device, 1, &frame.fence), "vkResetFences");
    const Derived& d = sim->derived();
    const SimView view{
        .sim = sim.get(),
        .points = points.get(),
        .step = !controls.paused,
        .view_proj = cam.view_proj(params.domain, swapchain.extent()),
        .box_lo = glm::vec3(static_cast<float>(d.wall_lo)),
        .box_hi = glm::vec3(static_cast<float>(d.wall_hi))};
    record_frame(device, frame, swapchain, image_index, imgui, view);

    VkSemaphoreSubmitInfo wait{};
    wait.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    wait.semaphore = frame.image_available;
    wait.stageMask = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
    VkSemaphoreSubmitInfo signal{};
    signal.sType = VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO;
    signal.semaphore = swapchain.render_finished(image_index);
    signal.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
    VkCommandBufferSubmitInfo cmd_info{};
    cmd_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_SUBMIT_INFO;
    cmd_info.commandBuffer = frame.cmd;
    VkSubmitInfo2 submit{};
    submit.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO_2;
    submit.waitSemaphoreInfoCount = 1;
    submit.pWaitSemaphoreInfos = &wait;
    submit.commandBufferInfoCount = 1;
    submit.pCommandBufferInfos = &cmd_info;
    submit.signalSemaphoreInfoCount = 1;
    submit.pSignalSemaphoreInfos = &signal;
    check(vkQueueSubmit2(ctx.queue(), 1, &submit, frame.fence),
          "vkQueueSubmit2");
    frame.timer_pending = true;
    if (view.step) {
      sim->advance_counters(kSubstepsPerFrame);
    }

    const VkSwapchainKHR handle = swapchain.handle();
    VkPresentInfoKHR present{};
    present.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
    present.waitSemaphoreCount = 1;
    present.pWaitSemaphores = &signal.semaphore;
    present.swapchainCount = 1;
    present.pSwapchains = &handle;
    present.pImageIndices = &image_index;
    const VkResult presented = vkQueuePresentKHR(ctx.queue(), &present);
    if (presented == VK_ERROR_OUT_OF_DATE_KHR ||
        presented == VK_SUBOPTIMAL_KHR || acquired == VK_SUBOPTIMAL_KHR) {
      dirty_reason = "present out of date/suboptimal";
    } else {
      check(presented, "vkQueuePresentKHR");
    }

    frame_index = (frame_index + 1) % kFramesInFlight;
    ++rendered;
  }

  vkDeviceWaitIdle(device);
  for (uint32_t i = 0; i < kFramesInFlight; ++i) {
    if (frames[i].timer_pending) {  // the last frames' timings
      stats.add_gpu(frames[i].timer->resolve());
      frames[i].timer_pending = false;
    }
  }

  const uint32_t errors = ctx.validation_error_count();
  if (verbose) {
    std::println("frames rendered: {} ({} loop iterations)", rendered,
                 iteration);
    std::println("swapchain extent: {}x{}; scene {} ({} particles, {} cells)",
                 swapchain.extent().width, swapchain.extent().height,
                 active_scene, sim->num_particles(), params.cells);
    std::println("frame interval ms (mean, includes vsync waits): {:.3f}",
                 stats.cpu_mean_ms());
    for (const auto& g : stats.gpu()) {
      std::println(
          "gpu {} ms (mean of {}): {:.4f}", g.name, g.samples,
          g.samples == 0 ? 0.0 : g.sum_ms / static_cast<double>(g.samples));
    }
  }
  std::println("validation: {}, errors: {}",
               ctx.validation_enabled() ? "on" : "off", errors);
  // An unattended --frames run is a test: validation errors fail it.
  return options.frames && errors != 0 ? 1 : 0;
}

}  // namespace

int run_viewer(const Options& options) {
#ifdef NDEBUG
  constexpr bool debug_build = false;
#else
  constexpr bool debug_build = true;
#endif
  const SdlVideo sdl;
  if (!sdl.ok) {
    std::println(stderr, "ckmpm: SDL_Init(SDL_INIT_VIDEO) failed: {}",
                 SDL_GetError());
    return 3;
  }
  const WindowPtr window(
      SDL_CreateWindow("ckmpm", kInitialWidth, kInitialHeight,
                       SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE |
                           (options.fullscreen ? SDL_WINDOW_FULLSCREEN : 0)));
  if (!window) {
    std::println(stderr, "ckmpm: SDL_CreateWindow failed: {}", SDL_GetError());
    return 3;
  }

  GpuContextDesc desc{};
  desc.enable_validation = debug_build || options.require_validation;
  desc.require_validation = options.require_validation;
  desc.adapter_substring = options.adapter;
  desc.window = window.get();
  // Declared after `window`: the context (which owns the surface) is destroyed
  // first.
  auto ctx = GpuContext::create(desc);
  if (!ctx) {
    std::println(stderr, "ckmpm: {}", ctx.error());
    return 3;
  }
  std::println("device: {}", (*ctx)->device_name());
  std::println("driver: {}", (*ctx)->driver_info());

  try {
    return run_loop(options, **ctx, window.get());
  } catch (const std::exception& e) {
    std::println(stderr, "ckmpm: viewer: {}", e.what());
    return 1;
  }
}

}  // namespace ckmpm
