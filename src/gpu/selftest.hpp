#pragma once

#include "app/cli.hpp"

namespace ckmpm {

// Headless GPU check: fills 1,048,576 uints with out[i] = 2*i in a compute
// shader, reads them back and verifies them under a "selftest_fill" timestamp
// scope. Returns 0 on pass, 1 on wrong data or validation errors, 3 if no
// Vulkan context.
int run_selftest(const Options& options);

}  // namespace ckmpm
