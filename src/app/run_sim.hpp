#pragma once

#include "app/cli.hpp"

namespace ckmpm {

// Headless simulation run (--run): builds the scene, runs options.steps
// substeps on the GPU (a batch of kBatch substeps recorded once and
// resubmitted, plus one remainder batch), prints per-pass GPU timings and
// optionally checks against the CPU stub (--check), writes a snapshot
// (--dump) and a JSON benchmark record (--bench). Never renders.
// Exit codes: 0 ok; 1 runtime error, --check out of tolerance or validation
// errors; 2 bad scene; 3 no usable Vulkan device.
int run_sim(const Options& options);

}  // namespace ckmpm
