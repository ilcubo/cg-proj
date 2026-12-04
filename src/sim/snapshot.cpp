#include "sim/snapshot.hpp"

#include <array>
#include <bit>
#include <cstddef>
#include <cstring>
#include <format>
#include <fstream>
#include <stdexcept>

namespace ckmpm {

namespace {

static_assert(std::endian::native == std::endian::little,
              "the snapshot format is little-endian and written raw");
static_assert(sizeof(glm::dvec3) == 3 * sizeof(double));
static_assert(sizeof(glm::dmat3) == 9 * sizeof(double));

constexpr size_t kHeaderSize = 64;
constexpr std::array<char, 8> kMagic{'C', 'K', 'P', 'S', 0, 0, 0, 1};
// Bytes per particle: x, v (3 doubles each), F, C (9 doubles each).
constexpr size_t kBytesPerParticle = (3 + 3 + 9 + 9) * sizeof(double);

struct Header {
  std::array<char, 8> magic;
  uint64_t count;
  uint64_t step;
  double time;
  uint32_t kernel;
  std::array<uint8_t, 28> pad;
};
static_assert(sizeof(Header) == kHeaderSize);
static_assert(offsetof(Header, kernel) == 32);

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

void save_snapshot(const std::filesystem::path& path,
                   const ParticleState& state, Kernel kernel) {
  const size_t n = state.size();
  if (state.v.size() != n || state.F.size() != n || state.C.size() != n) {
    throw std::invalid_argument("save_snapshot: array sizes differ");
  }
  Header header{};
  header.magic = kMagic;
  header.count = n;
  header.step = state.step;
  header.time = state.time;
  header.kernel = static_cast<uint32_t>(kernel);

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

std::expected<ParticleState, std::string> load_snapshot(
    const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) {
    return std::unexpected(std::format("{}: cannot open", path.string()));
  }
  Header header{};
  in.read(reinterpret_cast<char*>(&header), sizeof(header));
  const auto got = static_cast<size_t>(in.gcount());
  if (std::memcmp(header.magic.data(), kMagic.data(),
                  std::min<size_t>(got, kMagic.size())) != 0) {
    return std::unexpected(
        std::format("{}: not a CKPS snapshot (bad magic)", path.string()));
  }
  if (got < kHeaderSize) {
    return std::unexpected(
        std::format("{}: truncated (header is {} of {} bytes)", path.string(),
                    got, kHeaderSize));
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
  ParticleState s;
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
  return s;
}

}  // namespace ckmpm
