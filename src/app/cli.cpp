#include "app/cli.hpp"

#include <charconv>
#include <optional>

namespace ckmpm {

namespace {

using Error = std::unexpected<std::string>;

// The value after option `name`, or an error if it is missing or looks like
// another option.
std::expected<std::string_view, std::string> take_value(
    std::span<const std::string_view> args, std::size_t& i,
    std::string_view name, std::string_view what) {
  if (i + 1 >= args.size() || args[i + 1].empty() ||
      args[i + 1].starts_with("--")) {
    return Error(std::string(name) + " needs " + std::string(what));
  }
  return args[++i];
}

std::expected<uint32_t, std::string> positive(std::string_view value,
                                              std::string_view name,
                                              std::string_view what) {
  uint32_t n = 0;
  const auto [end, ec] =
      std::from_chars(value.data(), value.data() + value.size(), n);
  if (ec != std::errc{} || end != value.data() + value.size() || n == 0) {
    return Error(std::string(name) + " needs " + std::string(what) + ", got '" +
                 std::string(value) + "'");
  }
  return n;
}

std::expected<uint32_t, std::string> non_negative(std::string_view value,
                                                  std::string_view name,
                                                  std::string_view what) {
  uint32_t n = 0;
  const auto [end, ec] =
      std::from_chars(value.data(), value.data() + value.size(), n);
  if (ec != std::errc{} || end != value.data() + value.size()) {
    return Error(std::string(name) + " needs " + std::string(what) + ", got '" +
                 std::string(value) + "'");
  }
  return n;
}

std::string bad_value(std::string_view name, std::string_view value,
                      std::string_view allowed) {
  return std::string(name) + " must be " + std::string(allowed) + ", got '" +
         std::string(value) + "'";
}

}  // namespace

std::expected<Options, std::string> parse_cli(
    std::span<const std::string_view> args) {
  Options options;
  // First option seen that only --run uses, and that only the viewer uses
  // (checked after the loop, so the order of the options does not matter).
  std::optional<std::string_view> run_only;
  std::optional<std::string_view> viewer_only;
  bool trace_every_set = false;
  bool cells_set = false;
  bool coop_width_set = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view arg = args[i];
    if (arg == "--selftest") {
      options.selftest = true;
      options.headless = true;  // the self-test never opens a window
    } else if (arg == "--headless") {
      options.headless = true;
    } else if (arg == "--require-validation") {
      options.require_validation = true;
    } else if (arg == "--adapter") {
      const auto value = take_value(args, i, arg, "a GPU name");
      if (!value) {
        return Error(value.error());
      }
      options.adapter = std::string(*value);
    } else if (arg == "--frames") {
      if (i + 1 >= args.size()) {
        return Error(std::string("--frames needs a positive frame count"));
      }
      const auto n = positive(args[++i], arg, "a positive frame count");
      if (!n) {
        return Error(n.error());
      }
      options.frames = *n;
      viewer_only = viewer_only.value_or(arg);
    } else if (arg == "--fullscreen") {
      options.fullscreen = true;
      viewer_only = viewer_only.value_or(arg);
    } else if (arg == "--exercise-window") {
      options.exercise_window = true;
      viewer_only = viewer_only.value_or(arg);
    } else if (arg == "--run") {
      options.run = true;
      options.headless = true;  // a run never opens a window
    } else if (arg == "--kernel") {
      const auto value = take_value(args, i, arg, "q or ck");
      if (!value) {
        return Error(value.error());
      }
      if (*value == "q") {
        options.kernel = Kernel::Quadratic;
      } else if (*value == "ck") {
        options.kernel = Kernel::Compact;
      } else {
        return Error(bad_value(arg, *value, "q or ck"));
      }
    } else if (arg == "--strategy") {
      const auto value =
          take_value(args, i, arg, "glink, gcoop, gcser, satom or select");
      if (!value) {
        return Error(value.error());
      }
      options.select_strategy = false;
      if (*value == "select") {
        options.select_strategy = true;
        options.strategy = Strategy::GLink;
        run_only = run_only.value_or("--strategy select");
      } else if (*value == "glink") {
        options.strategy = Strategy::GLink;
      } else if (*value == "gcoop") {
        options.strategy = Strategy::GCoop;
      } else if (*value == "satom") {
        options.strategy = Strategy::SAtom;
      } else if (*value == "gcser") {
        options.strategy = Strategy::GCser;
      } else {
        return Error(
            bad_value(arg, *value, "glink, gcoop, gcser, satom or select"));
      }
    } else if (arg == "--scene") {
      const auto value = take_value(args, i, arg, "a scene name");
      if (!value) {
        return Error(value.error());
      }
      options.scene = std::string(*value);
    } else if (arg == "--cells") {
      const auto value = take_value(args, i, arg, "a positive cell count");
      if (!value) {
        return Error(value.error());
      }
      const auto n = positive(*value, arg, "a positive cell count");
      if (!n) {
        return Error(n.error());
      }
      options.cells = *n;
      cells_set = true;
    } else if (arg == "--steps") {
      const auto value = take_value(args, i, arg, "a positive step count");
      if (!value) {
        return Error(value.error());
      }
      const auto n = positive(*value, arg, "a positive step count");
      if (!n) {
        return Error(n.error());
      }
      options.steps = *n;
      run_only = run_only.value_or(arg);
    } else if (arg == "--warmup") {
      const auto value = take_value(args, i, arg, "a non-negative step count");
      if (!value) {
        return Error(value.error());
      }
      const auto n = non_negative(*value, arg, "a non-negative step count");
      if (!n) {
        return Error(n.error());
      }
      options.warmup = *n;
      run_only = run_only.value_or(arg);
    } else if (arg == "--dump" || arg == "--bench") {
      const auto value = take_value(args, i, arg, "a file path");
      if (!value) {
        return Error(value.error());
      }
      (arg == "--dump" ? options.dump : options.bench) =
          std::filesystem::path(std::string(*value));
      run_only = run_only.value_or(arg);
    } else if (arg == "--check") {
      options.check = true;
      run_only = run_only.value_or(arg);
    } else if (arg == "--check-every") {
      const auto value = take_value(args, i, arg, "a positive step interval");
      if (!value) {
        return Error(value.error());
      }
      const auto n = positive(*value, arg, "a positive step interval");
      if (!n) {
        return Error(n.error());
      }
      options.check_every = *n;
      options.check = true;
      run_only = run_only.value_or(arg);
    } else if (arg == "--trace") {
      const auto value = take_value(args, i, arg, "a CSV file path");
      if (!value) {
        return Error(value.error());
      }
      options.trace = std::filesystem::path(std::string(*value));
      run_only = run_only.value_or(arg);
    } else if (arg == "--trace-every") {
      const auto value = take_value(args, i, arg, "a positive step interval");
      if (!value) {
        return Error(value.error());
      }
      const auto n = positive(*value, arg, "a positive step interval");
      if (!n) {
        return Error(n.error());
      }
      options.trace_every = *n;
      trace_every_set = true;
      run_only = run_only.value_or(arg);
    } else if (arg == "--coop-width") {
      const auto value = take_value(args, i, arg, "8, 16, 32, 64 or 128");
      if (!value) {
        return Error(value.error());
      }
      const auto n = positive(*value, arg, "8, 16, 32, 64 or 128");
      if (!n || !valid_coop_width(*n)) {
        return Error(bad_value(arg, *value, "8, 16, 32, 64 or 128"));
      }
      options.coop_width = *n;
      coop_width_set = true;
    } else if (arg == "--no-pass-timers") {
      options.pass_timers = false;
      run_only = run_only.value_or(arg);
    } else {
      return Error("unknown option '" + std::string(arg) + "'");
    }
  }
  if (options.selftest && options.run) {
    return Error(std::string("--selftest and --run cannot be combined"));
  }
  if (cells_set && options.selftest) {
    return Error(std::string("--cells cannot be combined with --selftest"));
  }
  if (coop_width_set && options.strategy != Strategy::GCoop) {
    return Error(std::string("--coop-width needs --strategy gcoop"));
  }
  if (trace_every_set && !options.trace) {
    return Error(std::string("--trace-every needs --trace"));
  }
  if (run_only && !options.run) {
    return Error(std::string(*run_only) + " needs --run");
  }
  if (viewer_only && (options.run || options.selftest)) {
    return Error(std::string(*viewer_only) +
                 " is a viewer option; it cannot be combined with " +
                 (options.run ? "--run" : "--selftest"));
  }
  return options;
}

}  // namespace ckmpm
