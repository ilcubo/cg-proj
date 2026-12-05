#pragma once

#include <expected>
#include <filesystem>
#include <string>

#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

namespace ckmpm {

// Binary particle snapshot (.ckps), little-endian: a 64-byte header
// {char magic[8] = "CKPS\0\0\0\1"; uint64 count, step; double time;
//  uint32 kernel; uint8 pad[28]} followed by float64 arrays x[3n], v[3n],
// F[9n], C[9n] (matrices column-major). Throws std::runtime_error if the file
// cannot be written, std::invalid_argument if the state's arrays disagree in
// size.
void save_snapshot(const std::filesystem::path& path,
                   const ParticleState& state, Kernel kernel);

// The error text names the file (cannot open, bad magic, truncated, size
// mismatch).
std::expected<ParticleState, std::string> load_snapshot(
    const std::filesystem::path& path);

}  // namespace ckmpm
