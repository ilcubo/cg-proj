#include "app/cli.hpp"

#include <charconv>

namespace ckmpm {

std::expected<Options, std::string> parse_cli(std::span<const std::string_view> args) {
    Options options;
    for (std::size_t i = 0; i < args.size(); ++i) {
        const std::string_view arg = args[i];
        if (arg == "--selftest") {
            options.selftest = true;
            options.headless = true; // the self-test never opens a window
        } else if (arg == "--headless") {
            options.headless = true;
        } else if (arg == "--require-validation") {
            options.require_validation = true;
        } else if (arg == "--adapter") {
            if (i + 1 >= args.size() || args[i + 1].empty() || args[i + 1].starts_with("--")) {
                return std::unexpected(std::string("--adapter needs a GPU name"));
            }
            options.adapter = std::string(args[++i]);
        } else if (arg == "--frames") {
            if (i + 1 >= args.size()) {
                return std::unexpected(std::string("--frames needs a positive frame count"));
            }
            const std::string_view value = args[++i];
            uint32_t frames = 0;
            const auto [end, ec] =
                std::from_chars(value.data(), value.data() + value.size(), frames);
            if (ec != std::errc{} || end != value.data() + value.size() || frames == 0) {
                return std::unexpected("--frames needs a positive frame count, got '" +
                                       std::string(value) + "'");
            }
            options.frames = frames;
        } else if (arg == "--exercise-window") {
            options.exercise_window = true;
        } else {
            return std::unexpected("unknown option '" + std::string(arg) + "'");
        }
    }
    return options;
}

} // namespace ckmpm
