#include "viewer/viewer.hpp"

#include "gpu/barrier.hpp"
#include "gpu/context.hpp"
#include "gpu/timer.hpp"
#include "sim/gpu_simulator.hpp"
#include "sim/particles.hpp"
#include "sim/scene.hpp"
#include "viewer/camera.hpp"
#include "viewer/demo_state.hpp"
#include "viewer/frame_stats.hpp"
#include "viewer/imgui_layer.hpp"
#include "viewer/point_renderer.hpp"
#include "viewer/swapchain.hpp"
#include "viewer/ui.hpp"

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
// Simulation scopes of the most substeps a frame can run (the panel's speed
// slider; spec section 9's default is 8) plus "points" and "imgui".
constexpr uint32_t kMaxTimerScopes =
    (kMaxSubstepsPerFrame * GpuSimulator::kMaxScopesPerSubstep) + 2;
constexpr int kInitialWidth = 1280;
constexpr int kInitialHeight = 720;
// Frames after a rebuild, restart or material change that are not logged in
// the session's Q vs CK table (pipeline and cache warm-up).
constexpr uint64_t kLogWarmupFrames = 10;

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
  uint32_t substeps = 0;            // simulation substeps the scopes cover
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

// --- unattended UI exercise (--exercise-ui)
// -------------------------------------------------------------------------
// Drives panel actions through the same UiState / UiRequests path as the
// mouse and keyboard, so a --frames run with validation covers rebuilds, live
// parameter changes and the presentation and help windows.

enum class UiAction : std::uint8_t {
  KernelCk,
  StrategyGCoop,
  CoopWidth8,
  StrategyGCser,
  StrategySAtom,  // fails cleanly where float atomics are missing
  StrategyGLinkCells48,
  SceneJelly,
  LiveMaterial,
  LiveFixedDt,
  Substeps1,
  Substeps32,
  Pause,
  Step,
  Play,
  Restart,
  SceneDefaults,
  PresentationOn,
  HelpOn,
  HelpOffPresentationOff,
  ScaleAndPoints,
  BadSetup,  // cantilever needs >= 24 cells: must fail and keep running
  BackToStart,
  OtherKernel  // the start setup on the other kernel: a Q vs CK pair
};

constexpr std::array kUiActions = {UiAction::KernelCk,
                                   UiAction::StrategyGCoop,
                                   UiAction::CoopWidth8,
                                   UiAction::StrategyGCser,
                                   UiAction::StrategySAtom,
                                   UiAction::StrategyGLinkCells48,
                                   UiAction::SceneJelly,
                                   UiAction::LiveMaterial,
                                   UiAction::LiveFixedDt,
                                   UiAction::Substeps1,
                                   UiAction::Substeps32,
                                   UiAction::Pause,
                                   UiAction::Step,
                                   UiAction::Play,
                                   UiAction::Restart,
                                   UiAction::SceneDefaults,
                                   UiAction::PresentationOn,
                                   UiAction::HelpOn,
                                   UiAction::HelpOffPresentationOff,
                                   UiAction::ScaleAndPoints,
                                   UiAction::BadSetup,
                                   UiAction::BackToStart,
                                   UiAction::OtherKernel};
// The start setup runs long enough to log a Q vs CK comparison (more than
// kMinCompareFrames after warm-up), and so does the last action.
constexpr uint64_t kUiExerciseStart = 90;
// Loop iterations between actions: slow enough to watch (and record).
constexpr uint64_t kUiExerciseEvery = 45;
constexpr uint64_t kUiExerciseEnd =
    kUiExerciseStart + (kUiActions.size() * kUiExerciseEvery) + 90;

// Applies `action` to the panel state; returns its description.
std::string apply_ui_action(UiAction action, UiState& state,
                            UiRequests& requests, const SimSetup& start) {
  SimSetup next = state.setup;
  const auto setup = [&](const std::string& what) {
    if (next.scene != state.setup.scene) {
      state.live = scene_default_live(next.scene);
    }
    state.setup = next;
    requests.setup = next;
    return what + " -> " + setup_label(next) + ", " + next.scene;
  };
  switch (action) {
    case UiAction::KernelCk:
      next = with_kernel(next, Kernel::Compact);
      return setup("kernel CK");
    case UiAction::StrategyGCoop:
      next.strategy = Strategy::GCoop;
      return setup("strategy G-coop");
    case UiAction::CoopWidth8:
      next.coop_width = 8;
      return setup("G-coop width 8");
    case UiAction::StrategyGCser:
      next.strategy = Strategy::GCser;
      return setup("strategy G-cser");
    case UiAction::StrategySAtom:
      next.strategy = Strategy::SAtom;
      return setup("strategy S-atom");
    case UiAction::StrategyGLinkCells48:
      next.strategy = Strategy::GLink;
      next.cells = 48;
      return setup("strategy G-link, 48 cells");
    case UiAction::SceneJelly:
      next.scene = "jelly";
      return setup("scene jelly");
    case UiAction::LiveMaterial:
      state.live.E = 3e5;
      state.live.nu = 0.35;
      state.live.rho = 1200.0;
      state.live.gravity = {0.0, -4.0, 0.0};
      state.live.cfl = 0.25;
      requests.live = state.live;
      return "live: E 3e5 Pa, nu 0.35, rho 1200, g -4, CFL 0.25";
    case UiAction::LiveFixedDt:
      state.live.dt_override = 1e-4;
      requests.live = state.live;
      return "live: fixed dt 1e-4 s";
    case UiAction::Substeps1:
      state.substeps = 1;
      return "1 substep per frame";
    case UiAction::Substeps32:
      state.substeps = kMaxSubstepsPerFrame;
      return "32 substeps per frame";
    case UiAction::Pause:
      state.paused = true;
      return "pause";
    case UiAction::Step:
      state.paused = true;
      requests.step = true;
      return "step";
    case UiAction::Play:
      state.paused = false;
      return "play";
    case UiAction::Restart:
      requests.restart = true;
      return "restart";
    case UiAction::SceneDefaults:
      state.live = scene_default_live(state.setup.scene);
      requests.live = state.live;
      return "material: scene defaults";
    case UiAction::PresentationOn:
      state.presentation = true;
      return "presentation mode on";
    case UiAction::HelpOn:
      state.show_help = true;
      return "help on";
    case UiAction::HelpOffPresentationOff:
      state.show_help = false;
      state.presentation = false;
      return "help off, presentation mode off";
    case UiAction::ScaleAndPoints:
      state.ui_scale = 1.5F;
      state.point_pixels = 6.0F;
      state.auto_rotate = true;
      return "UI scale 1.5, 6 px points, auto-rotate";
    case UiAction::BadSetup:
      next.scene = "cantilever";
      next.cells = 8;
      return setup("cantilever at 8 cells (expected to fail)");
    case UiAction::BackToStart:
      state.ui_scale = 1.0F;
      state.point_pixels = kViewerDefaultPointPixels;
      state.substeps = kDefaultSubstepsPerFrame;
      state.auto_rotate = false;
      next = start;
      return setup("back to the start setup");
    case UiAction::OtherKernel:
      next =
          with_kernel(start, start.kernel == Kernel::Compact ? Kernel::Quadratic
                                                             : Kernel::Compact);
      return setup("start setup on the other kernel");
  }
  return "?";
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
  color.clearValue.color = kClearColor;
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
  uint32_t substeps;  // simulation substeps to record this frame (0: none)
  glm::mat4 view_proj;
  glm::vec3 box_lo;
  glm::vec3 box_hi;
  float point_pixels;
  PointStyle point_style;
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

  if (view.substeps > 0) {
    // The previous frame's vertex shader may still read the positions this
    // frame's g2p overwrites (frames in flight): execution dependency only.
    memory_barrier(cmd, VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT, VK_ACCESS_2_NONE,
                   VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT, VK_ACCESS_2_NONE);
    view.sim->record(cmd, &timer, view.substeps);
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
                      view.box_lo, view.box_hi, view.point_pixels,
                      view.point_style);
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

// The simulation on screen and what it was built from. `points` reads the
// simulator's position buffer, so it is declared (and destroyed) after `sim`.
struct ShownSim {
  SimSetup setup;
  SimParams params;
  ParticleState initial;
  std::unique_ptr<GpuSimulator> sim;
  std::unique_ptr<PointRenderer> points;
};

// Builds the simulation for `setup` with `live` on top of the scene's
// parameters. Throws (std::invalid_argument for scenes that do not fit the
// grid, std::runtime_error for Vulkan errors) and then leaves nothing behind.
ShownSim build_sim(GpuContext& ctx, VkFormat format, const SimSetup& setup,
                   const LiveParams& live) {
  ShownSim s;
  s.setup = setup;
  s.params = make_sim_params(setup, live);
  s.initial = make_scene(s.params, setup.scene);
  s.sim = GpuSimulator::create(ctx, s.params, s.initial);
  s.points = std::make_unique<PointRenderer>(ctx, format, s.sim->positions());
  return s;
}

SimSetup start_setup(const Options& options) {
  return SimSetup{.scene = options.scene,
                  .kernel = options.kernel,
                  .strategy = options.strategy,
                  .coop_width = options.coop_width.value_or(
                      default_coop_width(options.kernel)),
                  .cells = options.cells};
}

int run_loop(const Options& options, GpuContext& ctx, SDL_Window* window) {
  const bool verbose = options.frames.has_value() || options.exercise_window ||
                       options.exercise_ui;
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
  const SimSetup first_setup = start_setup(options);
  ShownSim shown = build_sim(ctx, swapchain.format(), first_setup,
                             scene_default_live(first_setup.scene));
  UiState ui;
  ui.setup = shown.setup;
  ui.live = live_params_of(shown.params);
  ui.presentation = options.presentation;
  SessionLog session_log;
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

  FrameStats stats;
  struct PendingRebuild {
    SimSetup setup;
    LiveParams live;
    bool drawn = false;
  };
  std::optional<PendingRebuild> pending_rebuild;

  // Waits for the GPU and drops the timings still in flight (they belong to
  // the simulation that is being replaced).
  auto drain = [&]() {
    vkDeviceWaitIdle(device);
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
      if (frames[i].timer_pending) {
        static_cast<void>(frames[i].timer->resolve());
        frames[i].timer_pending = false;
      }
    }
  };
  auto execute_pending_rebuild = [&]() {
    if (!pending_rebuild) {
      return;
    }
    const PendingRebuild pending = std::move(*pending_rebuild);
    pending_rebuild.reset();
    std::optional<std::string> error;
    try {
      // Built before the old one is released, so a failure (a scene that
      // does not fit the grid, out of memory) changes nothing.
      vkDeviceWaitIdle(device);
      ShownSim next =
          build_sim(ctx, swapchain.format(), pending.setup, pending.live);
      drain();
      shown.points.reset();
      shown.sim.reset();
      shown = std::move(next);
      stats.reset();
    } catch (const std::exception& e) {
      error = e.what();
    }
    if (error) {
      ui.error = human_rebuild_error(*error, pending.setup);
      ui.error_detail = *error;
      ui.setup = shown.setup;
      ui.live = live_params_of(shown.params);
      show_toast(ui, "Not applied: " + ui.error, true);
      if (verbose) {
        std::println("rebuild failed (kept {}, {}): {}",
                     setup_label(shown.setup), shown.setup.scene, *error);
      }
    } else {
      ui.setup = shown.setup;
      ui.live = live_params_of(shown.params);
      ui.error.clear();
      ui.error_detail.clear();
      show_toast(ui, std::format("Restarted: {} on {}",
                                 setup_label(shown.setup), shown.setup.scene));
      if (verbose) {
        std::println("rebuilt: {}, {} ({} particles)", setup_label(shown.setup),
                     shown.setup.scene, shown.sim->num_particles());
      }
    }
  };
  // Applies what the panel, the keyboard or the --exercise-ui script asked
  // for. Valid setups queue a 1-frame scrim before blocking on build_sim.
  auto apply_requests = [&](const UiRequests& req) {
    if (req.clear_log) {
      session_log.clear();
    }
    if (pending_rebuild) {
      // Active state stays frozen while the pre-rebuild scrim frame presents.
    } else if (req.setup) {
      std::optional<std::string> error =
          check_setup(*req.setup, ctx.float32_atomic_add());
      if (!error) {
        error = check_live(ui.live);
      }
      if (error) {
        ui.error = *error;
        ui.error_detail = *error;
        ui.setup = shown.setup;
        ui.live = live_params_of(shown.params);
        show_toast(ui, "Not applied: " + *error, true);
        if (verbose) {
          std::println("rebuild failed (kept {}, {}): {}",
                       setup_label(shown.setup), shown.setup.scene, *error);
        }
      } else {
        pending_rebuild = PendingRebuild{
            .setup = *req.setup, .live = ui.live, .drawn = false};
      }
    } else if (req.live) {
      try {
        const SimParams next = make_sim_params(shown.setup, *req.live);
        vkDeviceWaitIdle(device);  // no frame in flight reads the uniforms
        shown.sim->set_live_params(next);
        shown.params = next;
        ui.error.clear();
        ui.error_detail.clear();
        if (verbose) {
          std::println("live parameters applied: dt {:.4g} s",
                       shown.sim->derived().dt);
        }
      } catch (const std::exception& e) {
        ui.error = human_rebuild_error(e.what(), shown.setup);
        ui.error_detail = e.what();
        ui.live = live_params_of(shown.params);
        show_toast(ui, "Not applied: " + ui.error, true);
      }
    }
    if (!pending_rebuild && req.restart) {
      vkDeviceWaitIdle(device);  // no frame in flight reads the buffers
      shown.sim->upload(shown.initial);
      show_toast(ui, "Restarted from the initial state");
    }
    if (req.reset_camera) {
      cam.reset();
    }
    if (req.toggle_fullscreen) {
      const bool full =
          (SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN) != 0;
      SDL_SetWindowFullscreen(window, !full);
    }
  };

  bool running = true;
  const char* dirty_reason = nullptr;  // set when the swapchain must be rebuilt
  bool skipping = false;
  uint64_t iteration = 0;
  uint64_t rendered = 0;
  uint32_t frame_index = 0;
  std::size_t next_step = 0;
  std::size_t next_ui_action = 0;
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
    if (pending_rebuild && pending_rebuild->drawn) {
      execute_pending_rebuild();
      last_frame_start.reset();
    }
    const bool exercise_done =
        !pending_rebuild.has_value() &&
        (!options.exercise_window || iteration >= kExerciseEnd) &&
        (!options.exercise_ui || iteration >= kUiExerciseEnd);
    // With --frames, stop once both the frame count and any exercise are done;
    // without it, a self-driven exercise run stops when its script ends.
    const bool frames_done =
        options.frames ? rendered >= *options.frames
                       : options.exercise_window || options.exercise_ui;
    if (frames_done && exercise_done) {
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
      stats.add_gpu(frame.timer->resolve(), frame.substeps);
      frame.timer_pending = false;
      if (frame.substeps > 0 && stats.sim_frames() > kLogWarmupFrames) {
        session_log.add(shown.setup, shown.sim->num_particles(),
                        stats.last_sim_ms_per_substep());
      }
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

    imgui.set_scale(ImGuiLayer::content_scale(window), ui.effective_ui_scale());
    imgui.new_frame();
    stats.update_display(ImGui::GetTime(), 0.5);
    UiRequests requests;
    const bool scrim_drawn = pending_rebuild.has_value();
    if (!scrim_drawn) {
      handle_shortcuts(ui, requests);
      if (options.exercise_ui && next_ui_action < kUiActions.size() &&
          iteration >= kUiExerciseStart + (next_ui_action * kUiExerciseEvery)) {
        const std::string what = apply_ui_action(kUiActions[next_ui_action++],
                                                 ui, requests, first_setup);
        std::println("exercise-ui: iteration {}, frame {}: {}", iteration,
                     rendered, what);
      }
    }
    build_ui(
        UiView{.ctx = &ctx,
               .swapchain = &swapchain,
               .stats = &stats,
               .log = &session_log,
               .sim = shown.sim.get(),
               .active = &shown.setup,
               .rebuilding = scrim_drawn ? &pending_rebuild->setup : nullptr},
        ui, requests, requested_mode);
    imgui.end_frame();
    apply_requests(requests);
    const float auto_turn =
        ui.auto_rotate ? ui.rotate_speed * ImGui::GetIO().DeltaTime : 0.0F;
    cam.rotate(requests.orbit_yaw + auto_turn, requests.orbit_pitch);
    if (requests.zoom != 0.0F) {
      cam.zoom(requests.zoom);
    }

    check(vkResetFences(device, 1, &frame.fence), "vkResetFences");
    const Derived& d = shown.sim->derived();
    const uint32_t substeps =
        (!scrim_drawn && !pending_rebuild && (!ui.paused || requests.step))
            ? ui.substeps
            : 0;
    const SimView view{
        .sim = shown.sim.get(),
        .points = shown.points.get(),
        .substeps = substeps,
        .view_proj = cam.view_proj(shown.params.domain, swapchain.extent(),
                                   ui.panel_right_frac),
        .box_lo = glm::vec3(static_cast<float>(d.wall_lo)),
        .box_hi = glm::vec3(static_cast<float>(d.wall_hi)),
        .point_pixels = ui.point_pixels * SDL_GetWindowPixelDensity(window),
        .point_style = PointStyle::for_kernel(shown.setup.kernel)};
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
    frame.substeps = substeps;
    if (substeps > 0) {
      shown.sim->advance_counters(substeps);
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
    if (scrim_drawn && pending_rebuild) {
      pending_rebuild->drawn = true;
    }

    frame_index = (frame_index + 1) % kFramesInFlight;
    ++rendered;
  }

  vkDeviceWaitIdle(device);
  for (uint32_t i = 0; i < kFramesInFlight; ++i) {
    if (frames[i].timer_pending) {  // the last frames' timings
      stats.add_gpu(frames[i].timer->resolve(), frames[i].substeps);
      frames[i].timer_pending = false;
    }
  }

  const uint32_t errors = ctx.validation_error_count();
  if (verbose) {
    std::println("frames rendered: {} ({} loop iterations)", rendered,
                 iteration);
    std::println("swapchain extent: {}x{}; scene {} ({} particles, {} cells)",
                 swapchain.extent().width, swapchain.extent().height,
                 shown.setup.scene, shown.sim->num_particles(),
                 shown.params.cells);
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
  const WindowPtr window(SDL_CreateWindow(
      "ckmpm", kInitialWidth, kInitialHeight,
      SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY |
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
