#include "app/cli.hpp"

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
        } else {
            return std::unexpected("unknown option '" + std::string(arg) + "'");
        }
    }
    return options;
}

} // namespace ckmpm
