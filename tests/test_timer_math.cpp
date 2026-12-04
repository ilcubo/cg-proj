#include "gpu/timer.hpp"

#include <doctest/doctest.h>

#include <cmath>

TEST_CASE("ticks_to_ms: scales ticks by the timestamp period") {
  CHECK(std::abs(ckmpm::ticks_to_ms(1000, 3000, 52.083332, 64) - 0.104167) <=
        1e-6);
}

TEST_CASE("ticks_to_ms: one million 1 ns ticks is one millisecond") {
  CHECK(ckmpm::ticks_to_ms(0, 1'000'000, 1.0, 64) == 1.0);
}

TEST_CASE("ticks_to_ms: masks to valid_bits and handles wrap-around") {
  // 36 valid bits: 0xF'FFFF'FFF0 -> 0x10 wraps to 0x20 = 32 ticks.
  CHECK(std::abs(ckmpm::ticks_to_ms(0xF'FFFF'FFF0, 0x10, 1.0, 36) - 3.2e-5) <=
        1e-12);
}
