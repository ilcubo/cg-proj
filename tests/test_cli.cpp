#include "app/cli.hpp"

#include <doctest/doctest.h>

#include <initializer_list>
#include <string_view>
#include <vector>

namespace {

std::expected<ckmpm::Options, std::string> parse(std::initializer_list<std::string_view> args) {
    const std::vector<std::string_view> v(args);
    return ckmpm::parse_cli(v);
}

} // namespace

TEST_CASE("parse_cli: no arguments gives defaults") {
    const auto r = parse({});
    REQUIRE(r.has_value());
    CHECK_FALSE(r->selftest);
    CHECK_FALSE(r->headless);
    CHECK_FALSE(r->require_validation);
    CHECK_FALSE(r->adapter.has_value());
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
    CHECK(*r->adapter == "RTX");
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
