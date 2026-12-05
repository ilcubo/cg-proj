#include <ckmpm/shaders.hpp>

#include <doctest/doctest.h>

TEST_CASE("embedded selftest shader is SPIR-V") {
  const auto words = ckmpm::shaders::selftest_comp;
  REQUIRE(words.size() > 5);
  CHECK(words[0] == 0x07230203U);  // SPIR-V magic number
}

TEST_CASE("embedded P2G strategy shaders are SPIR-V") {
  const std::initializer_list<std::span<const uint32_t>> shaders = {
      ckmpm::shaders::bins_clear_comp,      ckmpm::shaders::bins_count_comp,
      ckmpm::shaders::bins_scan_block_comp, ckmpm::shaders::bins_scan_add_comp,
      ckmpm::shaders::bins_fill_comp,       ckmpm::shaders::p2g_gcoop_w32_comp,
      ckmpm::shaders::p2g_satom_comp,       ckmpm::shaders::p2g_gcser_comp,
  };
  for (const auto words : shaders) {
    REQUIRE(words.size() > 5);
    CHECK(words[0] == 0x07230203U);
  }
}
