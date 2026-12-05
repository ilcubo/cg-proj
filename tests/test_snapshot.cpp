#include "sim/particles.hpp"
#include "sim/sim_params.hpp"
#include "sim/snapshot.hpp"

#include <doctest/doctest.h>

#include <array>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>

using namespace ckmpm;

namespace {

std::filesystem::path temp_file(const char* name) {
  return std::filesystem::temp_directory_path() / name;
}

ParticleState sample() {
  ParticleState s = ParticleState::with_count(3);
  for (size_t i = 0; i < 3; ++i) {
    const auto k = static_cast<double>(i + 1);
    s.x[i] = {0.1 * k, 0.2 * k, 0.3 * k};
    s.v[i] = {-1.5 * k, 2.25 * k, 1.0 / (3.0 * k)};
    s.F[i] = glm::dmat3(1.0 + (0.01 * k));
    s.F[i][1][2] = 0.125 * k;
    s.C[i][0][1] = 7.0 * k;
    s.C[i][2][0] = -3.5 * k;
  }
  s.step = 12345;
  s.time = 0.0123456789;
  return s;
}

SnapshotInfo sample_info() {
  return {.kernel = Kernel::Compact,
          .cells = 48,
          .ppc = 27,
          .domain = 1.5,
          .dt = 2.5e-4};
}

}  // namespace

TEST_CASE("snapshot: round trip is exact") {
  const auto path = temp_file("ckmpm_test_roundtrip.ckps");
  const ParticleState s = sample();
  save_snapshot(path, s, sample_info());
  CHECK(std::filesystem::file_size(path) == 64 + (3 * 8 * 24));
  const auto loaded = load_snapshot(path);
  REQUIRE(loaded.has_value());
  const ParticleState& got = loaded->state;
  CHECK(got.size() == 3);
  CHECK(got.step == s.step);
  CHECK(got.time == s.time);
  for (size_t i = 0; i < 3; ++i) {
    CHECK(got.x[i] == s.x[i]);
    CHECK(got.v[i] == s.v[i]);
    CHECK(got.F[i] == s.F[i]);
    CHECK(got.C[i] == s.C[i]);
  }
  CHECK(loaded->info.kernel == Kernel::Compact);
  CHECK(loaded->info.cells == 48);
  CHECK(loaded->info.ppc == 27);
  CHECK(loaded->info.domain == 1.5);
  CHECK(loaded->info.dt == 2.5e-4);
  std::filesystem::remove(path);
}

TEST_CASE("snapshot: header layout") {
  const auto path = temp_file("ckmpm_test_header.ckps");
  save_snapshot(path, sample(), sample_info());
  std::array<char, 64> head{};
  {
    // Closed before remove(): Windows cannot delete a file that is open.
    std::ifstream in(path, std::ios::binary);
    in.read(head.data(), head.size());
  }
  CHECK(std::string(head.data(), 4) == "CKPS");
  CHECK(head[4] == 0);
  CHECK(head[7] == 2);    // format version
  CHECK(head[8] == 3);    // count, little-endian
  CHECK(head[32] == 1);   // kernel = Compact
  CHECK(head[36] == 48);  // cells
  CHECK(head[40] == 27);  // ppc
  double domain = 0.0;
  double dt = 0.0;
  std::memcpy(&domain, head.data() + 48, sizeof(double));
  std::memcpy(&dt, head.data() + 56, sizeof(double));
  CHECK(domain == 1.5);
  CHECK(dt == 2.5e-4);
  std::filesystem::remove(path);
}

TEST_CASE("snapshot: wrong magic names the file") {
  const auto path = temp_file("ckmpm_test_badmagic.ckps");
  {
    std::ofstream out(path, std::ios::binary);
    out << std::string(200, 'X');
  }
  const auto loaded = load_snapshot(path);
  REQUIRE_FALSE(loaded.has_value());
  CHECK(loaded.error().find(path.string()) != std::string::npos);
  std::filesystem::remove(path);
}

TEST_CASE("snapshot: truncated file is reported") {
  const auto path = temp_file("ckmpm_test_truncated.ckps");
  save_snapshot(path, sample(), sample_info());
  std::filesystem::resize_file(path, 100);
  const auto loaded = load_snapshot(path);
  REQUIRE_FALSE(loaded.has_value());
  CHECK(loaded.error().find("truncated") != std::string::npos);
  CHECK(loaded.error().find(path.string()) != std::string::npos);
  std::filesystem::remove(path);
}

TEST_CASE("snapshot: missing file is an error, not an exception") {
  const auto path = temp_file("ckmpm_test_does_not_exist.ckps");
  std::filesystem::remove(path);
  CHECK_FALSE(load_snapshot(path).has_value());
}

TEST_CASE("snapshot: version 1 files are rejected with the version") {
  const auto path = temp_file("ckmpm_test_v1.ckps");
  save_snapshot(path, sample(), sample_info());
  {
    std::fstream f(path, std::ios::binary | std::ios::in | std::ios::out);
    f.seekp(7);
    f.put(1);
  }
  const auto loaded = load_snapshot(path);
  REQUIRE_FALSE(loaded.has_value());
  CHECK(loaded.error().find("version 1") != std::string::npos);
  std::filesystem::remove(path);
}

TEST_CASE("snapshot: unknown kernel value is rejected") {
  const auto path = temp_file("ckmpm_test_badkernel.ckps");
  save_snapshot(path, sample(), sample_info());
  {
    std::fstream f(path, std::ios::binary | std::ios::in | std::ios::out);
    f.seekp(32);
    f.put(7);
  }
  const auto loaded = load_snapshot(path);
  REQUIRE_FALSE(loaded.has_value());
  CHECK(loaded.error().find("kernel") != std::string::npos);
  std::filesystem::remove(path);
}

TEST_CASE("snapshot: info from params and mismatch report") {
  SimParams params{};
  params.kernel = Kernel::Compact;
  const SnapshotInfo info = snapshot_info(params);
  CHECK(info.kernel == Kernel::Compact);
  CHECK(info.cells == params.cells);
  CHECK(info.ppc == params.ppc);
  CHECK(info.domain == params.domain);
  CHECK(info.dt == derive(params).dt);
  CHECK_FALSE(snapshot_mismatch(info, params).has_value());

  SimParams q = params;
  q.kernel = Kernel::Quadratic;
  CHECK(snapshot_mismatch(info, q).value_or("").find("kernel") !=
        std::string::npos);

  SimParams finer = params;
  finer.cells = 64;
  CHECK(snapshot_mismatch(info, finer).value_or("").find("cells") !=
        std::string::npos);
}
