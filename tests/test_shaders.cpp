#include <ckmpm/shaders.hpp>

#include <doctest/doctest.h>

TEST_CASE("embedded selftest shader is SPIR-V") {
    const auto words = ckmpm::shaders::selftest_comp;
    REQUIRE(words.size() > 5);
    CHECK(words[0] == 0x07230203U); // SPIR-V magic number
}
