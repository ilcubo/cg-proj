#include "app/cli.hpp"
#include "app/run_sim.hpp"
#include "gpu/selftest.hpp"
#include "viewer/viewer.hpp"

#include <cstdio>
#include <print>
#include <string_view>
#include <vector>

// run_selftest/run_viewer catch their own exceptions; anything else (e.g.
// std::println failing on a closed stderr) may terminate the process.
int main(int argc, char** argv) {  // NOLINT(bugprone-exception-escape)
  const std::vector<std::string_view> args(argv + (argc > 0 ? 1 : 0),
                                           argv + argc);
  const auto options = ckmpm::parse_cli(args);
  if (!options) {
    std::println(stderr, "ckmpm: {}", options.error());
    return 2;
  }
  if (options->selftest) {
    return ckmpm::run_selftest(*options);
  }
  if (options->run) {
    return ckmpm::run_sim(*options);
  }
  if (options->headless) {
    std::println(stderr,
                 "ckmpm: --headless needs --selftest or --run (the viewer "
                 "needs a window)");
    return 2;
  }
  return ckmpm::run_viewer(*options);
}
