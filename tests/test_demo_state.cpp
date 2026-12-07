#include "gpu/timer.hpp"
#include "sim/scene.hpp"
#include "sim/sim_params.hpp"
#include "viewer/camera.hpp"
#include "viewer/demo_state.hpp"
#include "viewer/frame_stats.hpp"

#include <doctest/doctest.h>
#include <glm/vec4.hpp>

#include <limits>
#include <optional>
#include <ostream>  // doctest prints std::string_view (MSVC needs it)
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

using namespace ckmpm;

TEST_CASE("demo_state: scene defaults match apply_scene_params") {
  const LiveParams block = scene_default_live("block");
  CHECK(block == live_params_of(SimParams{}));
  CHECK(scene_default_live("cantilever-small").E == doctest::Approx(5e6));
  CHECK(scene_default_live("jelly-wall").gravity == glm::dvec3(0.0));
  CHECK_THROWS_AS(scene_default_live("nope"), std::invalid_argument);
}

TEST_CASE("demo_state: make_sim_params puts the live values over the scene") {
  SimSetup setup;
  setup.scene = "cantilever-small";
  setup.kernel = Kernel::Compact;
  setup.strategy = Strategy::GCoop;
  setup.coop_width = 8;
  setup.cells = 48;
  LiveParams live = scene_default_live(setup.scene);
  SimParams p = make_sim_params(setup, live);
  CHECK(p.E == doctest::Approx(5e6));
  CHECK(p.cells == 48U);
  CHECK(p.kernel == Kernel::Compact);
  CHECK(p.strategy == Strategy::GCoop);
  CHECK(p.coop_width == 8U);
  REQUIRE(p.pin_x.has_value());  // scene-only parameter is kept
  CHECK(p.pin_x.value_or(0.0) == doctest::Approx(0.25));

  live.E = 2e5;
  live.gravity = {1.0, 2.0, 3.0};
  live.dt_override = 1e-4;
  p = make_sim_params(setup, live);
  CHECK(p.E == doctest::Approx(2e5));  // user value wins over the scene's
  CHECK(p.gravity == glm::dvec3(1.0, 2.0, 3.0));
  REQUIRE(p.dt_override.has_value());
  CHECK(derive(p).dt == doctest::Approx(1e-4));
  CHECK(live_params_of(p) == live);
}

TEST_CASE("demo_state: the start setup reproduces the CLI's parameters") {
  // The viewer used to build SimParams from the options and then call
  // apply_scene_params; the panel path must give the same result.
  for (const std::string_view scene : scene_names()) {
    CAPTURE(scene);
    SimParams old{};
    old.cells = 32;
    old.kernel = Kernel::Compact;
    old.strategy = Strategy::GLink;
    old.coop_width = default_coop_width(Kernel::Compact);
    apply_scene_params(old, scene);
    const SimSetup setup{.scene = std::string(scene),
                         .kernel = Kernel::Compact,
                         .strategy = Strategy::GLink,
                         .coop_width = default_coop_width(Kernel::Compact),
                         .cells = 32};
    const SimParams now = make_sim_params(setup, scene_default_live(scene));
    CHECK(now.E == old.E);
    CHECK(now.nu == old.nu);
    CHECK(now.rho == old.rho);
    CHECK(now.gravity == old.gravity);
    CHECK(now.cfl == old.cfl);
    CHECK(now.dt_override == old.dt_override);
    CHECK(now.pin_x == old.pin_x);
    CHECK(now.coop_width == old.coop_width);
  }
}

TEST_CASE("demo_state: check_setup") {
  const SimSetup ok;
  CHECK_FALSE(check_setup(ok, false).has_value());
  SimSetup s = ok;
  s.scene = "nope";
  CHECK(check_setup(s, true).has_value());
  s = ok;
  s.cells = kMinViewerCells - 1;
  CHECK(check_setup(s, true).has_value());
  s.cells = kMaxViewerCells + 1;
  CHECK(check_setup(s, true).has_value());
  s.cells = kMaxViewerCells;
  CHECK_FALSE(check_setup(s, true).has_value());
  s = ok;
  s.strategy = Strategy::GCoop;
  s.coop_width = 24;
  CHECK(check_setup(s, true).has_value());
  s.coop_width = 64;
  CHECK_FALSE(check_setup(s, true).has_value());
  s.coop_width = 24;  // ignored unless the strategy is G-coop
  s.strategy = Strategy::GLink;
  CHECK_FALSE(check_setup(s, true).has_value());
  s.strategy = Strategy::SAtom;
  CHECK(check_setup(s, false).has_value());
  CHECK_FALSE(check_setup(s, true).has_value());
}

TEST_CASE("demo_state: check_live") {
  const LiveParams ok;
  CHECK_FALSE(check_live(ok).has_value());
  LiveParams l = ok;
  l.E = 0.0;
  CHECK(check_live(l).has_value());
  l = ok;
  l.nu = 0.5;
  CHECK(check_live(l).has_value());
  l.nu = 0.49;
  CHECK_FALSE(check_live(l).has_value());
  l = ok;
  l.rho = -1.0;
  CHECK(check_live(l).has_value());
  l = ok;
  l.gravity.y = std::numeric_limits<double>::infinity();
  CHECK(check_live(l).has_value());
  l = ok;
  l.cfl = 0.0;
  CHECK(check_live(l).has_value());
  l.cfl = 1.5;
  CHECK(check_live(l).has_value());
  l = ok;
  l.dt_override = 0.0;
  CHECK(check_live(l).has_value());
  l.dt_override = 1e-5;
  CHECK_FALSE(check_live(l).has_value());
  // Whatever check_live accepts, derive() accepts too.
  CHECK_NOTHROW(derive(make_sim_params(SimSetup{}, l)));
}

TEST_CASE("demo_state: with_kernel moves a default G-coop width along") {
  SimSetup s;
  s.strategy = Strategy::GCoop;
  s.coop_width = default_coop_width(Kernel::Quadratic);
  const SimSetup ck = with_kernel(s, Kernel::Compact);
  CHECK(ck.kernel == Kernel::Compact);
  CHECK(ck.coop_width == default_coop_width(Kernel::Compact));
  CHECK(with_kernel(ck, Kernel::Quadratic).coop_width ==
        default_coop_width(Kernel::Quadratic));
  s.coop_width = 64;  // a width the user picked stays
  CHECK(with_kernel(s, Kernel::Compact).coop_width == 64U);
}

TEST_CASE("demo_state: setup_changes and labels") {
  const SimSetup a;
  SimSetup b = a;
  CHECK(setup_changes(a, b).empty());
  b.kernel = Kernel::Compact;
  b.cells = 64;
  const auto changed = setup_changes(a, b);
  REQUIRE(changed.size() == 2);
  CHECK(changed[0] == "kernel");
  CHECK(changed[1] == "cells");
  b.strategy = Strategy::GCoop;
  b.coop_width = 16;
  CHECK(setup_label(b) == "CK, G-coop/16, 64^3");
  CHECK(setup_label(a) == "Q, G-link, 32^3");
  for (const std::string_view scene : scene_names()) {
    CHECK_FALSE(scene_description(scene).empty());
  }
}

TEST_CASE("demo_state: session log pairs Q and CK runs of the same setup") {
  SessionLog log;
  SimSetup q;
  q.scene = "jelly";
  q.cells = 64;
  SimSetup ck = with_kernel(q, Kernel::Compact);
  CHECK(log.counterpart(q) == nullptr);
  log.add(q, 1000, 1.0);
  log.add(q, 1000, 3.0);
  log.add(q, 1000, -1.0);  // invalid samples are ignored
  REQUIRE(log.find(q) != nullptr);
  CHECK(log.find(q)->frames == 2U);
  CHECK(log.find(q)->mean_ms() == doctest::Approx(2.0));
  CHECK(log.counterpart(q) == nullptr);
  log.add(ck, 1000, 1.5);
  REQUIRE(log.counterpart(q) != nullptr);
  CHECK(log.counterpart(q)->setup == ck);
  CHECK(log.counterpart(ck)->setup == q);

  SimSetup other_grid = ck;
  other_grid.cells = 32;
  CHECK_FALSE(comparable_across_kernels(q, other_grid));
  SimSetup other_strategy = ck;
  other_strategy.strategy = Strategy::SAtom;
  CHECK_FALSE(comparable_across_kernels(q, other_strategy));
  CHECK_FALSE(comparable_across_kernels(q, q));

  // G-coop: each kernel at its own default width compares, as do equal
  // widths; a default against a non-default does not.
  SimSetup gq = q;
  gq.strategy = Strategy::GCoop;
  gq.coop_width = default_coop_width(Kernel::Quadratic);
  const SimSetup gck = with_kernel(gq, Kernel::Compact);
  CHECK(comparable_across_kernels(gq, gck));
  SimSetup gck64 = gck;
  gck64.coop_width = 64;
  CHECK_FALSE(comparable_across_kernels(gq, gck64));
  SimSetup gq64 = gq;
  gq64.coop_width = 64;
  CHECK(comparable_across_kernels(gq64, gck64));

  log.clear();
  CHECK(log.entries().empty());
}

TEST_CASE("frame_stats: per-frame totals and per-substep simulation time") {
  FrameStats stats;
  const std::vector<TimedScope> frame{
      {.name = "material", .ms = 1.0}, {.name = "p2g", .ms = 2.0},
      {.name = "p2g", .ms = 2.0},      {.name = "material", .ms = 1.0},
      {.name = "points", .ms = 0.5},   {.name = "imgui", .ms = 0.25}};
  stats.add_gpu(frame, 2);
  REQUIRE(stats.gpu().size() == 4);
  CHECK(stats.gpu()[0].name == "material");
  CHECK(stats.gpu()[0].sim);
  CHECK(stats.gpu()[0].last_ms == doctest::Approx(2.0));  // per frame
  CHECK(stats.gpu()[0].avg_ms_per_substep == doctest::Approx(1.0));
  CHECK(stats.gpu()[1].avg_ms_per_substep == doctest::Approx(2.0));
  CHECK_FALSE(stats.gpu()[2].sim);  // points
  CHECK_FALSE(stats.gpu()[3].sim);  // imgui
  CHECK(stats.sim_frames() == 1U);
  CHECK(stats.last_sim_ms_per_substep() == doctest::Approx(3.0));
  CHECK(stats.sim_ms_per_substep() == doctest::Approx(3.0));
  CHECK(stats.history_count() == 1U);
  CHECK(stats.history()[0] == doctest::Approx(3.0F));

  // A paused frame has only the render scopes: no simulation sample.
  stats.add_gpu({{.name = "points", .ms = 0.5}, {.name = "imgui", .ms = 0.25}},
                0);
  CHECK(stats.sim_frames() == 1U);
  CHECK(stats.gpu()[2].samples == 2U);
  CHECK(stats.gpu()[0].samples == 1U);

  // Moving average and plain mean.
  stats.add_gpu({{.name = "material", .ms = 4.0}, {.name = "p2g", .ms = 4.0}},
                1);
  CHECK(stats.last_sim_ms_per_substep() == doctest::Approx(8.0));
  CHECK(stats.sim_ms_per_substep() ==
        doctest::Approx(3.0 + (FrameStats::kSmoothing * 5.0)));
  CHECK(stats.gpu()[0].sum_ms == doctest::Approx(6.0));

  stats.add_cpu_frame(10.0);
  stats.add_cpu_frame(20.0);
  CHECK(stats.cpu_mean_ms() == doctest::Approx(15.0));
  CHECK(stats.cpu_avg_ms() ==
        doctest::Approx(10.0 + (FrameStats::kSmoothing * 10.0)));

  stats.reset();
  CHECK(stats.gpu().empty());
  CHECK(stats.sim_frames() == 0U);
  CHECK(stats.history_count() == 0U);
}

TEST_CASE("frame_stats: history is a ring of the newest samples") {
  FrameStats stats;
  for (std::size_t i = 0; i < FrameStats::kHistory + 5; ++i) {
    stats.add_gpu({{.name = "g2p", .ms = static_cast<double>(i)}}, 1);
  }
  CHECK(stats.history_count() == FrameStats::kHistory);
  CHECK(stats.history_offset() == 5U);
  // The oldest kept sample is i = 5, at the offset.
  CHECK(stats.history()[stats.history_offset()] == doctest::Approx(5.0F));
}

TEST_CASE("demo_state: scene_min_cells matches make_scene thresholds") {
  for (const std::string_view scene : scene_names()) {
    CAPTURE(scene);
    const uint32_t min_cells = scene_min_cells(scene);
    CHECK(min_cells >= kMinViewerCells);
    SimSetup ok;
    ok.scene = std::string(scene);
    ok.cells = min_cells;
    const SimParams params = make_sim_params(ok, scene_default_live(scene));
    CHECK(make_scene(params, scene).size() > 0U);
    if (min_cells > kMinViewerCells) {
      SimSetup too_small = ok;
      too_small.cells = min_cells - 1U;
      const SimParams bad_params =
          make_sim_params(too_small, scene_default_live(scene));
      CHECK_THROWS_AS(make_scene(bad_params, scene), std::invalid_argument);
    }
  }
  CHECK(smallest_valid_cells_preset("cantilever", 16) == 32U);
  CHECK(smallest_valid_cells_preset("uniform", 16) == 32U);
  CHECK(smallest_valid_cells_preset("cantilever", 48) == 48U);
  SimSetup bad_cantilever;
  bad_cantilever.scene = "cantilever";
  bad_cantilever.cells = 8;
  CHECK(check_setup(bad_cantilever, true).has_value());
  bad_cantilever.cells = 16;
  CHECK(check_setup(bad_cantilever, true).has_value());
  bad_cantilever.cells = 24;
  CHECK_FALSE(check_setup(bad_cantilever, true).has_value());
}

TEST_CASE("demo_state: human errors, customized check, and formatting") {
  SimSetup s;
  s.scene = "cantilever";
  s.cells = 128;
  CHECK(human_rebuild_error(
            "vmaCreateBuffer failed (VK_ERROR_OUT_OF_DEVICE_MEMORY)", s)
            .find("memory") != std::string::npos);
  CHECK(
      human_rebuild_error("make_block: box [0.125, 0.75] outside the walls", s)
          .find("24") != std::string::npos);

  LiveParams live = scene_default_live("jelly");
  CHECK_FALSE(is_material_customized("jelly", live));
  live.E *= 2.0;
  CHECK(is_material_customized("jelly", live));

  CHECK(std::string_view(strategy_display(Strategy::GLink))
            .find("linked lists") != std::string_view::npos);
  CHECK(std::string_view(strategy_display(Strategy::SAtom))
            .find("float atomics") != std::string_view::npos);

  const auto fast_small = compare_verdict(0.71, 0.678);
  CHECK(fast_small.outcome == CompareOutcome::CkFaster);
  CHECK(fast_small.sentence == "CK is 4.5% faster than Q");

  const auto fast_big = compare_verdict(1.0, 0.78);
  CHECK(fast_big.outcome == CompareOutcome::CkFaster);
  CHECK(fast_big.sentence == "CK is 22% faster than Q");

  const auto tie = compare_verdict(1.0, 1.002);
  CHECK(tie.outcome == CompareOutcome::Tie);
  CHECK(tie.sentence == "CK and Q match (~0%)");

  const auto slow = compare_verdict(0.648, 0.675);
  CHECK(slow.outcome == CompareOutcome::CkSlower);
  CHECK(slow.sentence == "CK is 1.04\u00d7 slower than Q");

  CHECK(format_ms_compact(0.678) == "0.68 ms");
  CHECK(format_ms_compact(12.34) == "12.3 ms");
  CHECK(format_ms_compact(123.4) == "123 ms");
  CHECK(format_pass_time(0.1234) == "123 \u00b5s");
  CHECK(format_pass_time(2.34) == "2.34 ms");
}

TEST_CASE("frame_stats: display snapshot throttles updates to interval") {
  FrameStats stats;
  stats.add_cpu_frame(16.0);
  stats.add_gpu({{.name = "p2g", .ms = 3.0}}, 1);
  stats.update_display(1.0, 0.5);
  REQUIRE(stats.display().valid);
  CHECK(stats.display().sim_frames == 1U);
  CHECK(stats.display().sim_ms_per_substep == doctest::Approx(3.0));

  stats.add_gpu({{.name = "p2g", .ms = 8.0}}, 1);
  stats.update_display(1.2, 0.5);
  CHECK(stats.display().sim_ms_per_substep == doctest::Approx(3.0));

  stats.update_display(1.5, 0.5);
  CHECK(stats.display().sim_ms_per_substep ==
        doctest::Approx(3.0 + (FrameStats::kSmoothing * 5.0)));

  stats.reset();
  CHECK_FALSE(stats.display().valid);
}

TEST_CASE("camera: principal point offset shifts domain centre in NDC") {
  const OrbitCamera cam;
  const VkExtent2D extent{.width = 1280, .height = 800};
  const glm::vec4 centre(0.5F, 0.5F, 0.5F, 1.0F);

  const glm::vec4 centered = cam.view_proj(1.0, extent, 0.0F) * centre;
  CHECK(centered.x / centered.w == doctest::Approx(0.0F).epsilon(1e-5F));

  const glm::vec4 shifted = cam.view_proj(1.0, extent, 0.25F) * centre;
  CHECK(shifted.x / shifted.w == doctest::Approx(0.25F).epsilon(1e-5F));
}
