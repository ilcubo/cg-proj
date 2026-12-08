#include "app/cli.hpp"

#include <doctest/doctest.h>

#include <initializer_list>
#include <string_view>
#include <vector>

namespace {

std::expected<ckmpm::Options, std::string> parse(
    std::initializer_list<std::string_view> args) {
  const std::vector<std::string_view> v(args);
  return ckmpm::parse_cli(v);
}

}  // namespace

TEST_CASE("parse_cli: no arguments gives defaults") {
  const auto r = parse({});
  REQUIRE(r.has_value());
  CHECK_FALSE(r->selftest);
  CHECK_FALSE(r->headless);
  CHECK_FALSE(r->require_validation);
  CHECK_FALSE(r->adapter.has_value());
  CHECK_FALSE(r->frames.has_value());
  CHECK_FALSE(r->exercise_window);
}

TEST_CASE("parse_cli: --selftest implies headless") {
  const auto r = parse({"--selftest"});
  REQUIRE(r.has_value());
  CHECK(r->selftest);
  CHECK(r->headless);
}

TEST_CASE("parse_cli: --headless and --require-validation") {
  const auto r = parse({"--headless", "--require-validation"});
  REQUIRE(r.has_value());
  CHECK_FALSE(r->selftest);
  CHECK(r->headless);
  CHECK(r->require_validation);
}

TEST_CASE("parse_cli: --adapter takes a value") {
  const auto r = parse({"--adapter", "RTX"});
  REQUIRE(r.has_value());
  REQUIRE(r->adapter.has_value());
  CHECK(r->adapter == "RTX");
}

TEST_CASE("parse_cli: --adapter without a value is an error") {
  const auto r = parse({"--adapter"});
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().find("--adapter") != std::string::npos);
}

TEST_CASE("parse_cli: unknown option is an error naming it") {
  const auto r = parse({"--bogus"});
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().find("--bogus") != std::string::npos);
}

TEST_CASE("parse_cli: --adapter followed by another option is an error") {
  const auto r = parse({"--adapter", "--headless"});
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().find("--adapter") != std::string::npos);
}

TEST_CASE("parse_cli: --adapter with an empty value is an error") {
  const auto r = parse({"--adapter", ""});
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().find("--adapter") != std::string::npos);
}

TEST_CASE("parse_cli: --frames takes a positive count") {
  const auto r = parse({"--frames", "120", "--exercise-window"});
  REQUIRE(r.has_value());
  REQUIRE(r->frames.has_value());
  CHECK(r->frames == 120U);
  CHECK(r->exercise_window);
}

TEST_CASE(
    "parse_cli: --frames rejects missing, zero, negative and non-numeric "
    "values") {
  for (const auto& args :
       {std::vector<std::string_view>{"--frames"},
        std::vector<std::string_view>{"--frames", "0"},
        std::vector<std::string_view>{"--frames", "-3"},
        std::vector<std::string_view>{"--frames", "12x"},
        std::vector<std::string_view>{"--frames", ""},
        std::vector<std::string_view>{"--frames", "99999999999"}}) {
    const auto r = ckmpm::parse_cli(args);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().find("--frames") != std::string::npos);
  }
}

TEST_CASE("parse_cli: --run defaults") {
  const auto r = parse({"--run"});
  REQUIRE(r.has_value());
  CHECK(r->run);
  CHECK(r->headless);
  CHECK(r->kernel == ckmpm::Kernel::Quadratic);
  CHECK(r->strategy == ckmpm::Strategy::GLink);
  CHECK(r->scene == "block");
  CHECK(r->cells == 32);
  CHECK(r->steps == 100);
  CHECK(r->warmup == 0);
  CHECK_FALSE(r->dump.has_value());
  CHECK_FALSE(r->bench.has_value());
  CHECK_FALSE(r->check);
  CHECK_FALSE(r->check_every.has_value());
}

TEST_CASE("parse_cli: --run with --cells and --warmup") {
  const auto r =
      parse({"--run", "--cells", "64", "--warmup", "32", "--steps", "16"});
  REQUIRE(r.has_value());
  CHECK(r->cells == 64U);
  CHECK(r->warmup == 32U);
  CHECK(r->steps == 16U);

  const auto r_zero = parse({"--run", "--warmup", "0"});
  REQUIRE(r_zero.has_value());
  CHECK(r_zero->warmup == 0U);
}

TEST_CASE("parse_cli: --cells rejects invalid values") {
  for (const auto& args :
       {std::vector<std::string_view>{"--run", "--cells"},
        std::vector<std::string_view>{"--run", "--cells", "0"},
        std::vector<std::string_view>{"--run", "--cells", "-4"},
        std::vector<std::string_view>{"--run", "--cells", "64x"}}) {
    CAPTURE(args.back());
    const auto r = ckmpm::parse_cli(args);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().find("--cells") != std::string::npos);
  }
}

TEST_CASE("parse_cli: --warmup rejects invalid values") {
  for (const auto& args :
       {std::vector<std::string_view>{"--run", "--warmup"},
        std::vector<std::string_view>{"--run", "--warmup", "-1"},
        std::vector<std::string_view>{"--run", "--warmup", "abc"}}) {
    CAPTURE(args.back());
    const auto r = ckmpm::parse_cli(args);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().find("--warmup") != std::string::npos);
  }
}

TEST_CASE("parse_cli: --run with kernel, steps, strategy, dump, bench") {
  const auto r = parse({"--run", "--kernel", "ck", "--steps", "21",
                        "--strategy", "satom", "--dump", "out.ckps", "--bench",
                        "b.json", "--check", "--scene", "block"});
  REQUIRE(r.has_value());
  CHECK(r->kernel == ckmpm::Kernel::Compact);
  CHECK(r->steps == 21);
  CHECK(r->strategy == ckmpm::Strategy::SAtom);
  CHECK(r->dump.value_or("").string() == "out.ckps");
  CHECK(r->bench.value_or("").string() == "b.json");
  CHECK(r->check);
}

TEST_CASE("parse_cli: bad --kernel names the value") {
  const auto r = parse({"--run", "--kernel", "x"});
  REQUIRE_FALSE(r.has_value());
  CHECK(r.error().find("'x'") != std::string::npos);
}

TEST_CASE("parse_cli: --steps 0 is an error") {
  CHECK_FALSE(parse({"--run", "--steps", "0"}).has_value());
}

TEST_CASE("parse_cli: --dump without a path is an error") {
  CHECK_FALSE(parse({"--run", "--dump"}).has_value());
  CHECK_FALSE(parse({"--run", "--dump", "--check"}).has_value());
}

TEST_CASE("parse_cli: --strategy gcoop and glink parse") {
  CHECK(parse({"--strategy", "gcoop"})->strategy == ckmpm::Strategy::GCoop);
  CHECK(parse({"--strategy", "glink"})->strategy == ckmpm::Strategy::GLink);
  CHECK_FALSE(parse({"--strategy", "fast"}).has_value());
}

TEST_CASE("parse_cli: run-only options without --run are errors naming them") {
  for (const auto& args :
       {std::vector<std::string_view>{"--steps", "5"},
        std::vector<std::string_view>{"--warmup", "16"},
        std::vector<std::string_view>{"--dump", "a.ckps"},
        std::vector<std::string_view>{"--bench", "b.json"},
        std::vector<std::string_view>{"--check"},
        std::vector<std::string_view>{"--check-every", "50"},
        std::vector<std::string_view>{"--trace", "t.csv"},
        std::vector<std::string_view>{"--no-pass-timers"},
        std::vector<std::string_view>{"--fuse-grids"},
        std::vector<std::string_view>{"--renderdoc-capture"}}) {
    CAPTURE(args[0]);
    const auto r = ckmpm::parse_cli(args);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().find(args[0]) != std::string::npos);
    CHECK(r.error().find("--run") != std::string::npos);
  }
}

TEST_CASE(
    "parse_cli: viewer-only options with --run or --selftest are errors") {
  for (const auto& args :
       {std::vector<std::string_view>{"--run", "--frames", "3"},
        std::vector<std::string_view>{"--run", "--exercise-window"},
        std::vector<std::string_view>{"--run", "--fullscreen"},
        std::vector<std::string_view>{"--run", "--presentation"},
        std::vector<std::string_view>{"--selftest", "--exercise-ui"},
        std::vector<std::string_view>{"--selftest", "--frames", "3"}}) {
    CAPTURE(args[1]);
    const auto r = ckmpm::parse_cli(args);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().find(args[1]) != std::string::npos);
  }
}

TEST_CASE("parse_cli: --selftest and --run together are an error") {
  CHECK_FALSE(parse({"--selftest", "--run"}).has_value());
}

TEST_CASE("parse_cli: --no-pass-timers turns pass timers off") {
  CHECK(parse({"--run"})->pass_timers);
  const auto r = parse({"--run", "--no-pass-timers"});
  REQUIRE(r.has_value());
  CHECK_FALSE(r->pass_timers);
}

TEST_CASE("parse_cli: --fuse-grids is off by default, on with --run") {
  CHECK_FALSE(parse({"--run"})->fuse_grids);
  const auto r = parse({"--run", "--fuse-grids"});
  REQUIRE(r.has_value());
  CHECK(r->fuse_grids);
}

TEST_CASE("parse_cli: --renderdoc-capture is off by default, on with --run") {
  CHECK_FALSE(parse({"--run"})->renderdoc_capture);
  const auto r = parse({"--run", "--renderdoc-capture"});
  REQUIRE(r.has_value());
  CHECK(r->renderdoc_capture);
}

TEST_CASE(
    "parse_cli: --check-every takes a positive interval and enables --check") {
  const auto r = parse({"--run", "--steps", "200", "--check-every", "50"});
  REQUIRE(r.has_value());
  CHECK(r->check);
  CHECK(r->check_every.value_or(0U) == 50U);

  const auto both =
      parse({"--run", "--check", "--check-every", "25", "--steps", "100"});
  REQUIRE(both.has_value());
  CHECK(both->check);
  CHECK(both->check_every.value_or(0U) == 25U);
}

TEST_CASE(
    "parse_cli: --check-every rejects missing, zero, negative, non-numeric") {
  for (const auto& args :
       {std::vector<std::string_view>{"--run", "--check-every"},
        std::vector<std::string_view>{"--run", "--check-every", "0"},
        std::vector<std::string_view>{"--run", "--check-every", "-10"},
        std::vector<std::string_view>{"--run", "--check-every", "12x"},
        std::vector<std::string_view>{"--run", "--check-every", "--check"}}) {
    const auto r = ckmpm::parse_cli(args);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().find("--check-every") != std::string::npos);
  }
}

TEST_CASE("parse_cli: --trace takes a path; --trace-every defaults to 100") {
  const auto r = parse({"--run", "--trace", "t.csv"});
  REQUIRE(r.has_value());
  CHECK(r->trace.value_or("") == "t.csv");
  CHECK(r->trace_every == 100U);
  CHECK_FALSE(r->check);

  const auto every = parse({"--run", "--trace", "t.csv", "--trace-every", "7"});
  REQUIRE(every.has_value());
  CHECK(every->trace_every == 7U);
}

TEST_CASE("parse_cli: --trace-every needs --trace and a positive interval") {
  for (const auto& args :
       {std::vector<std::string_view>{"--run", "--trace-every", "10"},
        std::vector<std::string_view>{"--run", "--trace", "t.csv",
                                      "--trace-every", "0"},
        std::vector<std::string_view>{"--run", "--trace"}}) {
    const auto r = ckmpm::parse_cli(args);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().find("--trace") != std::string::npos);
  }
}

TEST_CASE("parse_cli: the viewer takes --cells and --fullscreen") {
  const auto r = parse({"--cells", "64", "--scene", "uniform", "--fullscreen"});
  REQUIRE(r.has_value());
  CHECK(r->cells == 64U);
  CHECK(r->fullscreen);
  CHECK_FALSE(parse({})->fullscreen);
  CHECK_FALSE(parse({"--selftest", "--cells", "64"}).has_value());
}

TEST_CASE("parse_cli: the viewer takes --presentation and --exercise-ui") {
  const auto r = parse({"--presentation", "--frames", "10", "--exercise-ui"});
  REQUIRE(r.has_value());
  CHECK(r->presentation);
  CHECK(r->exercise_ui);
  const auto none = parse({});
  REQUIRE(none.has_value());
  CHECK_FALSE(none->presentation);
  CHECK_FALSE(none->exercise_ui);
}

TEST_CASE("parse_cli: --strategy gcser and --coop-width for gcoop") {
  CHECK(parse({"--strategy", "gcser"})->strategy == ckmpm::Strategy::GCser);
  CHECK_FALSE(parse({})->coop_width.has_value());  // default per kernel
  const auto r = parse({"--run", "--strategy", "gcoop", "--coop-width", "16"});
  REQUIRE(r.has_value());
  CHECK(r->coop_width == 16U);
  // The viewer takes it too.
  CHECK(parse({"--strategy", "gcoop", "--coop-width", "64"})->coop_width ==
        64U);
}

TEST_CASE("parse_cli: --coop-width rejects bad widths and other strategies") {
  for (const auto& args : {
           std::vector<std::string_view>{"--strategy", "gcoop", "--coop-width",
                                         "24"},
           std::vector<std::string_view>{"--strategy", "gcoop", "--coop-width",
                                         "4"},
           std::vector<std::string_view>{"--strategy", "gcoop", "--coop-width",
                                         "256"},
           std::vector<std::string_view>{"--strategy", "gcoop", "--coop-width"},
           std::vector<std::string_view>{"--coop-width", "16"},
           std::vector<std::string_view>{"--strategy", "gcser", "--coop-width",
                                         "16"},
       }) {
    const auto r = ckmpm::parse_cli(args);
    REQUIRE_FALSE(r.has_value());
    CHECK(r.error().find("--coop-width") != std::string::npos);
  }
}

TEST_CASE("parse_cli: --strategy select is --run only") {
  const auto r = parse({"--run", "--strategy", "select"});
  REQUIRE(r.has_value());
  CHECK(r->select_strategy);
  const auto later =
      parse({"--run", "--strategy", "select", "--strategy", "gcoop"});
  REQUIRE(later.has_value());
  CHECK_FALSE(later->select_strategy);
  CHECK(later->strategy == ckmpm::Strategy::GCoop);
  CHECK(parse({"--strategy", "select"}).error() ==
        "--strategy select needs --run");
  CHECK(
      parse({"--run", "--strategy", "select", "--coop-width", "16"}).error() ==
      "--coop-width needs --strategy gcoop");
}

TEST_CASE("parse_cli: --record with --run, defaults and options") {
  const auto r = parse({"--run", "--record", "frames"});
  REQUIRE(r.has_value());
  CHECK(r->record == std::filesystem::path("frames"));
  CHECK(r->record_fps == 30);
  CHECK(r->record_width == 1280);
  CHECK(r->record_height == 720);

  const auto r2 = parse({"--record-size", "1920x1080", "--record-fps", "60",
                         "--record", "out", "--run"});
  REQUIRE(r2.has_value());
  CHECK(r2->record_fps == 60);
  CHECK(r2->record_width == 1920);
  CHECK(r2->record_height == 1080);
}

TEST_CASE("parse_cli: --record errors") {
  CHECK(parse({"--record", "out"}).error() == "--record needs --run");
  CHECK(parse({"--run", "--record-fps", "30"}).error() ==
        "--record-fps needs --record");
  CHECK(parse({"--run", "--record-size", "640x480"}).error() ==
        "--record-size needs --record");
  CHECK_FALSE(parse({"--run", "--record", "o", "--record-fps", "0"}));
  CHECK_FALSE(parse({"--run", "--record"}));
  for (const std::string_view bad :
       {"1280", "1281x720", "8x8", "16384x16", "x720", "1280x", "1280x720p"}) {
    CAPTURE(bad);
    CHECK_FALSE(parse({"--run", "--record", "o", "--record-size", bad}));
  }
}

TEST_CASE("parse_size: WxH, even, in [16, 8192]") {
  CHECK(ckmpm::parse_size("16x8192") ==
        std::pair<uint32_t, uint32_t>{16, 8192});
  CHECK_FALSE(ckmpm::parse_size("15x16"));
  CHECK_FALSE(ckmpm::parse_size("16x8194"));
  CHECK_FALSE(ckmpm::parse_size("-16x16"));
}

TEST_CASE("parse_cli: --strategy satomfx with its options") {
  const auto r = parse({"--run", "--strategy", "satomfx"});
  REQUIRE(r.has_value());
  CHECK(r->strategy == ckmpm::Strategy::SAtomFx);
  CHECK(r->fx_scale_log2 == ckmpm::kDefaultFxScaleLog2);
  CHECK(r->fx_subgroup);

  const auto s = parse({"--run", "--strategy", "satomfx", "--fx-scale-log2",
                        "20", "--fx-no-subgroup"});
  REQUIRE(s.has_value());
  CHECK(s->fx_scale_log2 == 20);
  CHECK_FALSE(s->fx_subgroup);
}

TEST_CASE("parse_cli: S-atom-fx options need --strategy satomfx") {
  const auto scale = parse({"--run", "--fx-scale-log2", "20"});
  REQUIRE_FALSE(scale.has_value());
  CHECK(scale.error().find("--fx-scale-log2") != std::string::npos);
  const auto direct =
      parse({"--run", "--strategy", "satom", "--fx-no-subgroup"});
  REQUIRE_FALSE(direct.has_value());
  CHECK(direct.error().find("--fx-no-subgroup") != std::string::npos);
}

TEST_CASE("parse_cli: --fx-scale-log2 rejects values outside [8, 28]") {
  for (const char* bad : {"7", "29", "0", "x"}) {
    CAPTURE(bad);
    CHECK_FALSE(
        parse({"--run", "--strategy", "satomfx", "--fx-scale-log2", bad})
            .has_value());
  }
}
