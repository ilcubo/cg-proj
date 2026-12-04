#include "app/cli.hpp"
#include "gpu/selftest.hpp"

#include <cstdio>
#include <print>
#include <string_view>
#include <vector>

int main(int argc, char **argv) {
    const std::vector<std::string_view> args(argv + (argc > 0 ? 1 : 0), argv + argc);
    const auto options = ckmpm::parse_cli(args);
    if (!options) {
        std::println(stderr, "ckmpm: {}", options.error());
        return 2;
    }
    if (options->selftest) {
        return ckmpm::run_selftest(*options);
    }
    // The viewer is wired up in a later task.
    std::println("ckmpm {}", CKMPM_VERSION);
    return 0;
}
