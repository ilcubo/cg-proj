#pragma once

#include <expected>
#include <filesystem>
#include <optional>
#include <string>

#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

namespace ckmpm {

// The run configuration a snapshot was taken with.
struct SnapshotInfo {
  Kernel kernel = Kernel::Quadratic;
  uint32_t cells = 0;   // grid cells per axis
  uint32_t ppc = 0;     // particles per cell
  double domain = 0.0;  // cube side in m
  double dt = 0.0;      // substep in s
};

struct Snapshot {
  ParticleState state;
  SnapshotInfo info;
};

// `params`' kernel, cells, ppc, domain and derived dt.
SnapshotInfo snapshot_info(const SimParams& params);

// Why a snapshot taken with `file` cannot be compared with a run of `params`
// (first differing field, both values), or nullopt if they match.
std::optional<std::string> snapshot_mismatch(const SnapshotInfo& file,
                                             const SimParams& params);

// Binary particle snapshot (.ckps), format version 2, little-endian: a 64-byte
// header {char magic[8] = "CKPS\0\0\0\2"; uint64 count, step; double time;
// uint32 kernel, cells, ppc, reserved; double domain, dt} followed by float64
// arrays x[3n], v[3n], F[9n], C[9n] (matrices column-major). Throws
// std::runtime_error if the file cannot be written, std::invalid_argument if
// the state's arrays disagree in size.
void save_snapshot(const std::filesystem::path& path,
                   const ParticleState& state, const SnapshotInfo& info);

// The error text names the file (cannot open, bad magic, other version,
// unknown kernel, truncated, size mismatch).
std::expected<Snapshot, std::string> load_snapshot(
    const std::filesystem::path& path);

}  // namespace ckmpm
