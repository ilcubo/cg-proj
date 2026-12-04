#include "sim/particles.hpp"
#include "sim/sim_params.hpp"
#include "sim/snapshot.hpp"

#include <doctest/doctest.h>

#include <array>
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

}  // namespace

TEST_CASE("snapshot: round trip is exact") {
  const auto path = temp_file("ckmpm_test_roundtrip.ckps");
  const ParticleState s = sample();
  save_snapshot(path, s, Kernel::Compact);
  CHECK(std::filesystem::file_size(path) == 64 + (3 * 8 * 24));
  const auto loaded = load_snapshot(path);
  REQUIRE(loaded.has_value());
  CHECK(loaded->size() == 3);
  CHECK(loaded->step == s.step);
  CHECK(loaded->time == s.time);
  for (size_t i = 0; i < 3; ++i) {
    CHECK(loaded->x[i] == s.x[i]);
    CHECK(loaded->v[i] == s.v[i]);
    CHECK(loaded->F[i] == s.F[i]);
    CHECK(loaded->C[i] == s.C[i]);
  }
  std::filesystem::remove(path);
}

TEST_CASE("snapshot: header layout") {
  const auto path = temp_file("ckmpm_test_header.ckps");
  save_snapshot(path, sample(), Kernel::Compact);
  std::array<char, 64> head{};
  {
    // Closed before remove(): Windows cannot delete a file that is open.
    std::ifstream in(path, std::ios::binary);
    in.read(head.data(), head.size());
  }
  CHECK(std::string(head.data(), 4) == "CKPS");
  CHECK(head[4] == 0);
  CHECK(head[7] == 1);
  CHECK(head[8] == 3);   // count, little-endian
  CHECK(head[32] == 1);  // kernel = Compact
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
  save_snapshot(path, sample(), Kernel::Quadratic);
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
