#pragma once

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
};

// Parses arguments (without argv[0]). Returns an error message on bad input.
std::expected<Options, std::string> parse_cli(std::span<const std::string_view> args);

} // namespace ckmpm
