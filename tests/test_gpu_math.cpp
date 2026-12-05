#include "gpu/compute.hpp"

#include <doctest/doctest.h>

#include <stdexcept>
#include <string>

TEST_CASE("groups_for: rounds the item count up to whole workgroups") {
  CHECK(ckmpm::groups_for(0) == 0);
  CHECK(ckmpm::groups_for(1) == 1);
  CHECK(ckmpm::groups_for(64) == 1);
  CHECK(ckmpm::groups_for(65) == 2);
  CHECK(ckmpm::groups_for(100, 10) == 10);
  CHECK(ckmpm::groups_for(0xFFFF'FFFFU) == 0x0400'0000U);
}

TEST_CASE("check_dispatch: accepts up to the limit, names the work above it") {
  // 65535 groups of 64 = 4194240 items: the Vulkan minimum for x.
  CHECK_NOTHROW(ckmpm::check_dispatch(4'194'240U, 65'535U, "particles"));
  CHECK_NOTHROW(ckmpm::check_dispatch(0U, 65'535U, "particles"));
  try {
    ckmpm::check_dispatch(4'194'241U, 65'535U, "particles");
    FAIL("expected std::invalid_argument");
  } catch (const std::invalid_argument& e) {
    const std::string what = e.what();
    CHECK(what.find("particles") != std::string::npos);
    CHECK(what.find("4194241") != std::string::npos);
    CHECK(what.find("65535") != std::string::npos);
  }
}
