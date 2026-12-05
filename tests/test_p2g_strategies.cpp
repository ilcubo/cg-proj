#include "shared/sim_shared.h"
#include "sim/gpu_simulator.hpp"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <vector>

TEST_CASE("P2G strategy shared bindings and workgroup constants") {
  CHECK(ckmpm::gpu::kBindBinCount == 10);
  CHECK(ckmpm::gpu::kBindBinOffset == 11);
  CHECK(ckmpm::gpu::kBindBinCursor == 12);
  CHECK(ckmpm::gpu::kBindBinIndices == 13);
  CHECK(ckmpm::gpu::kBindBinScanL1 == 14);
  CHECK(ckmpm::gpu::kBindBinScanL2 == 15);
  CHECK(ckmpm::gpu::kCoopWorkgroupSize == 32);
  CHECK(ckmpm::gpu::kScanLocalSize == 128);
  CHECK(ckmpm::gpu::kScanBlockSize == 256);
  CHECK(ckmpm::GpuSimulator::kMaxScopesPerSubstep >= 12);
}

TEST_CASE("make_scan_plan: level counts across grid boundaries") {
  const auto p1 = ckmpm::make_scan_plan(1);
  CHECK(p1.num_levels == 1);
  CHECK(p1.level0_blocks == 1);
  CHECK(p1.level1_blocks == 0);
  CHECK(p1.level2_blocks == 0);

  const auto p256 = ckmpm::make_scan_plan(256);
  CHECK(p256.num_levels == 1);
  CHECK(p256.level0_blocks == 1);

  const auto p257 = ckmpm::make_scan_plan(257);
  CHECK(p257.num_levels == 2);
  CHECK(p257.level0_blocks == 2);
  CHECK(p257.level1_blocks == 1);

  const auto p32 = ckmpm::make_scan_plan(35'937);  // 33^3
  CHECK(p32.num_levels == 2);
  CHECK(p32.level0_blocks == 141);
  CHECK(p32.level1_blocks == 1);

  const auto p65536 = ckmpm::make_scan_plan(65'536);
  CHECK(p65536.num_levels == 2);
  CHECK(p65536.level0_blocks == 256);
  CHECK(p65536.level1_blocks == 1);

  const auto p65537 = ckmpm::make_scan_plan(65'537);
  CHECK(p65537.num_levels == 3);
  CHECK(p65537.level0_blocks == 257);
  CHECK(p65537.level1_blocks == 2);
  CHECK(p65537.level2_blocks == 1);

  const auto p64 = ckmpm::make_scan_plan(274'625);  // 65^3
  CHECK(p64.num_levels == 3);
  CHECK(p64.level0_blocks == 1073);
  CHECK(p64.level1_blocks == 5);
  CHECK(p64.level2_blocks == 1);

  const auto p128 = ckmpm::make_scan_plan(2'146'689);  // 129^3
  CHECK(p128.num_levels == 3);
  CHECK(p128.level0_blocks == 8386);
  CHECK(p128.level1_blocks == 33);
  CHECK(p128.level2_blocks == 1);

  const auto pmax = ckmpm::make_scan_plan(16'777'216);  // 256^3
  CHECK(pmax.num_levels == 3);
  CHECK(pmax.level0_blocks == 65'536);
  CHECK(pmax.level1_blocks == 256);
  CHECK(pmax.level2_blocks == 1);

  CHECK_THROWS_AS(ckmpm::make_scan_plan(0), std::invalid_argument);
  CHECK_THROWS_AS(ckmpm::make_scan_plan(16'777'217), std::invalid_argument);
}

TEST_CASE("find_bin_for_item: maps flat particle index to non-empty bin") {
  const auto check_counts = [](std::span<const uint32_t> counts) {
    std::vector<uint32_t> prefix(counts.size(), 0);
    uint32_t total = 0;
    for (size_t i = 0; i < counts.size(); ++i) {
      prefix[i] = total;
      total += counts[i];
    }
    uint32_t k = 0;
    for (size_t bin = 0; bin < counts.size(); ++bin) {
      for (uint32_t j = 0; j < counts[bin]; ++j) {
        CHECK(ckmpm::find_bin_for_item(prefix, k) == bin);
        ++k;
      }
    }
  };

  check_counts(std::array<uint32_t, 5>{0, 0, 3, 0, 2});  // leading & middle 0s
  check_counts(std::array<uint32_t, 4>{4, 0, 0, 0});     // trailing 0s
  check_counts(std::array<uint32_t, 1>{7});              // singleton
  check_counts(
      std::array<uint32_t, 8>{0, 64, 0, 64, 0, 1, 0, 64});  // clustered
}

TEST_CASE("p2g_gcoop_shader: one SPIR-V module per width") {
  std::vector<const uint32_t*> seen;
  for (const uint32_t w : {8U, 16U, 32U, 64U, 128U}) {
    const auto words = ckmpm::p2g_gcoop_shader(w);
    REQUIRE(words.size() > 5);
    CHECK(words[0] == 0x07230203U);
    CHECK(std::ranges::find(seen, words.data()) == seen.end());
    seen.push_back(words.data());
  }
  CHECK_THROWS_AS((void)ckmpm::p2g_gcoop_shader(24), std::invalid_argument);
  CHECK_THROWS_AS((void)ckmpm::p2g_gcoop_shader(256), std::invalid_argument);
}
