#pragma once

#include "app/cli.hpp"

namespace ckmpm {

// Opens the SDL3 window and runs the interactive viewer until the window is
// closed (or, with --frames, until that many frames are rendered). Exit codes:
// 0 normal close; 1 runtime error (or validation errors in a --frames run); 3
// SDL / Vulkan context creation failed.
//
// Frame loop (2 frames in flight), per frame:
//   wait fence -> resolve that frame's GpuTimer -> acquire -> record -> submit
//   -> present
// Later passes (simulation, particle rendering) go into record_frame() between
// GpuTimer::begin/end scopes.
int run_viewer(const Options& options);

}  // namespace ckmpm
