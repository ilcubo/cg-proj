#pragma once

namespace ckmpm {

class GpuContext;

// Verifies P2G strategies (G-coop and, when supported, S-atom) against G-link
// on both kernels, plus S-atom rejection when float32 atomic add is absent.
bool run_strategy_checks(GpuContext& ctx);

}  // namespace ckmpm
