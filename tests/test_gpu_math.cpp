#include "gpu/compute.hpp"

#include <doctest/doctest.h>

TEST_CASE("groups_for: rounds the item count up to whole workgroups") {
  CHECK(ckmpm::groups_for(0) == 0);
  CHECK(ckmpm::groups_for(1) == 1);
  CHECK(ckmpm::groups_for(64) == 1);
  CHECK(ckmpm::groups_for(65) == 2);
  CHECK(ckmpm::groups_for(100, 10) == 10);
  CHECK(ckmpm::groups_for(0xFFFF'FFFFU) == 0x0400'0000U);
}
