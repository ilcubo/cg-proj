#include "sim/snapshot.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstring>
#include <format>
#include <fstream>
#include <stdexcept>
#include <string_view>

namespace ckmpm {

namespace {

static_assert(std::endian::native == std::endian::little,
              "the snapshot format is little-endian and written raw");
static_assert(sizeof(glm::dvec3) == 3 * sizeof(double));
static_assert(sizeof(glm::dmat3) == 9 * sizeof(double));

constexpr size_t kHeaderSize = 64;
constexpr std::array<char, 8> kMagic{'C', 'K', 'P', 'S', 0, 0, 0, 2};
// The last magic byte is the format version.
constexpr size_t kVersionByte = 7;
// Bytes per particle: x, v (3 doubles each), F, C (9 doubles each).
constexpr size_t kBytesPerParticle = (3 + 3 + 9 + 9) * sizeof(double);

struct Header {
  std::array<char, 8> magic;
  uint64_t count;
  uint64_t step;
  double time;
  uint32_t kernel;
  uint32_t cells;
  uint32_t ppc;
  uint32_t reserved;
  double domain;
  double dt;
};
static_assert(sizeof(Header) == kHeaderSize);
static_assert(offsetof(Header, kernel) == 32);
static_assert(offsetof(Header, cells) == 36);
static_assert(offsetof(Header, ppc) == 40);
static_assert(offsetof(Header, domain) == 48);
static_assert(offsetof(Header, dt) == 56);

std::string_view kernel_name(Kernel k) {
  return k == Kernel::Compact ? "ck" : "q";
}

template <typename T>
void write_array(std::ofstream& out, const std::vector<T>& v) {
  out.write(reinterpret_cast<const char*>(v.data()),
            static_cast<std::streamsize>(v.size() * sizeof(T)));
}

template <typename T>
void read_array(std::ifstream& in, std::vector<T>& v, size_t n) {
  v.resize(n);
  in.read(reinterpret_cast<char*>(v.data()),
          static_cast<std::streamsize>(n * sizeof(T)));
}

}  // namespace

SnapshotInfo snapshot_info(const SimParams& params) {
  return {.kernel = params.kernel,
          .cells = params.cells,
          .ppc = params.ppc,
          .domain = params.domain,
          .dt = derive(params).dt};
}

std::optional<std::string> snapshot_mismatch(const SnapshotInfo& file,
                                             const SimParams& params) {
  const SnapshotInfo run = snapshot_info(params);
  if (file.kernel != run.kernel) {
    return std::format("kernel differs (snapshot {}, run {})",
                       kernel_name(file.kernel), kernel_name(run.kernel));
  }
  if (file.cells != run.cells) {
    return std::format("cells differ (snapshot {}, run {})", file.cells,
                       run.cells);
  }
  if (file.ppc != run.ppc) {
    return std::format("ppc differs (snapshot {}, run {})", file.ppc, run.ppc);
  }
  if (file.domain != run.domain) {
    return std::format("domain differs (snapshot {} m, run {} m)", file.domain,
                       run.domain);
  }
  if (file.dt != run.dt) {
    return std::format("dt differs (snapshot {:.9g} s, run {:.9g} s)", file.dt,
                       run.dt);
  }
  return std::nullopt;
}

void save_snapshot(const std::filesystem::path& path,
                   const ParticleState& state, const SnapshotInfo& info) {
  const size_t n = state.size();
  if (state.v.size() != n || state.F.size() != n || state.C.size() != n) {
    throw std::invalid_argument("save_snapshot: array sizes differ");
  }
  Header header{};
  header.magic = kMagic;
  header.count = n;
  header.step = state.step;
  header.time = state.time;
  header.kernel = static_cast<uint32_t>(info.kernel);
  header.cells = info.cells;
  header.ppc = info.ppc;
  header.domain = info.domain;
  header.dt = info.dt;

  std::ofstream out(path, std::ios::binary | std::ios::trunc);
  out.write(reinterpret_cast<const char*>(&header), sizeof(header));
  write_array(out, state.x);
  write_array(out, state.v);
  write_array(out, state.F);
  write_array(out, state.C);
  out.flush();
  if (!out) {
    throw std::runtime_error(
        std::format("save_snapshot: cannot write {}", path.string()));
  }
}

std::expected<Snapshot, std::string> load_snapshot(
    const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::unexpected(std::format("{}: cannot open", path.string()));
  }
  Header header{};
  in.read(reinterpret_cast<char*>(&header), sizeof(header));
  const auto got = static_cast<size_t>(in.gcount());
  if (std::memcmp(header.magic.data(), kMagic.data(),
                  std::min<size_t>(got, kVersionByte)) != 0) {
    return std::unexpected(
        std::format("{}: not a CKPS snapshot (bad magic)", path.string()));
  }
  if (got < kHeaderSize) {
    return std::unexpected(
        std::format("{}: truncated (header is {} of {} bytes)", path.string(),
                    got, kHeaderSize));
  }
  if (header.magic[kVersionByte] != kMagic[kVersionByte]) {
    return std::unexpected(std::format(
        "{}: snapshot format version {}, this build reads version {}",
        path.string(), static_cast<int>(header.magic[kVersionByte]),
        static_cast<int>(kMagic[kVersionByte])));
  }
  if (header.kernel > static_cast<uint32_t>(Kernel::Compact)) {
    return std::unexpected(std::format("{}: unknown kernel value {}",
                                       path.string(), header.kernel));
  }
  std::error_code ec;
  const uintmax_t file_size = std::filesystem::file_size(path, ec);
  if (ec) {
    return std::unexpected(
        std::format("{}: cannot get size ({})", path.string(), ec.message()));
  }
  // Compare in count units first so a corrupt count cannot overflow.
  const uintmax_t payload = file_size - kHeaderSize;
  if (header.count > payload / kBytesPerParticle) {
    return std::unexpected(
        std::format("{}: truncated ({} bytes of payload, {} particles need {})",
                    path.string(), payload, header.count,
                    header.count * kBytesPerParticle));
  }
  if (payload != header.count * kBytesPerParticle) {
    return std::unexpected(
        std::format("{}: size mismatch ({} bytes of payload for {} particles)",
                    path.string(), payload, header.count));
  }

  const auto n = static_cast<size_t>(header.count);
  Snapshot snap;
  ParticleState& s = snap.state;
  read_array(in, s.x, n);
  read_array(in, s.v, n);
  read_array(in, s.F, n);
  read_array(in, s.C, n);
  if (!in) {
    return std::unexpected(
        std::format("{}: truncated (read failed)", path.string()));
  }
  s.step = header.step;
  s.time = header.time;
  snap.info = {.kernel = static_cast<Kernel>(header.kernel),
               .cells = header.cells,
               .ppc = header.ppc,
               .domain = header.domain,
               .dt = header.dt};
  return snap;
}

}  // namespace ckmpm
