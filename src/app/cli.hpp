#pragma once

#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace ckmpm {

// Command-line options for the ckmpm executable.
struct Options {
    bool selftest = false;              // --selftest: headless GPU check, then exit
    bool headless = false;              // --headless: no window
    bool require_validation = false;    // --require-validation: missing layers is an error
    std::optional<std::string> adapter; // --adapter <name>: pick GPU by name substring
    // Verification aids (not in the original brief): run the viewer unattended.
    std::optional<uint32_t> frames; // --frames <n>: render n frames (n > 0), then exit
    bool exercise_window = false;   // --exercise-window: resize/maximize/minimize the window
};

// Parses arguments (without argv[0]). Returns an error message on bad input.
std::expected<Options, std::string> parse_cli(std::span<const std::string_view> args);

} // namespace ckmpm
