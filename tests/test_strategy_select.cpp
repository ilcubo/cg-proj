#include "sim/strategy_select.hpp"

#include <doctest/doctest.h>

using namespace ckmpm;

TEST_CASE("selection_candidates: G-link, G-coop 16 and 32, S-atom if atomics") {
  const auto without = selection_candidates(false, false);
  REQUIRE(without.size() == 4);
  CHECK(without[0].strategy == Strategy::GLink);
  CHECK(without[1].strategy == Strategy::GCoop);
  CHECK(without[1].coop_width == 16);
  CHECK(without[2].strategy == Strategy::GCoop);
  CHECK(without[2].coop_width == 32);
  const auto with = selection_candidates(true, false);
  REQUIRE(with.size() == 5);
  CHECK(with[3].strategy == Strategy::SAtom);
  for (const StrategyChoice& c : with) {
    CHECK(valid_coop_width(c.coop_width));
  }
}

TEST_CASE(
    "selection_candidates: S-atom-fx direct always, merged if supported") {
  const auto direct_only = selection_candidates(false, false);
  CHECK(direct_only.back().strategy == Strategy::SAtomFx);
  CHECK_FALSE(direct_only.back().fx_subgroup);
  const auto both = selection_candidates(true, true);
  REQUIRE(both.size() == 6);
  CHECK(both[4].strategy == Strategy::SAtomFx);
  CHECK_FALSE(both[4].fx_subgroup);
  CHECK(both[5].strategy == Strategy::SAtomFx);
  CHECK(both[5].fx_subgroup);
}
