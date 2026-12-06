#include "sim/strategy_select.hpp"

#include <doctest/doctest.h>

using namespace ckmpm;

TEST_CASE("selection_candidates: G-link, G-coop 16 and 32, S-atom if atomics") {
  const auto without = selection_candidates(false);
  REQUIRE(without.size() == 3);
  CHECK(without[0].strategy == Strategy::GLink);
  CHECK(without[1].strategy == Strategy::GCoop);
  CHECK(without[1].coop_width == 16);
  CHECK(without[2].strategy == Strategy::GCoop);
  CHECK(without[2].coop_width == 32);
  const auto with = selection_candidates(true);
  REQUIRE(with.size() == 4);
  CHECK(with[3].strategy == Strategy::SAtom);
  for (const StrategyChoice& c : with) {
    CHECK(valid_coop_width(c.coop_width));
  }
}
