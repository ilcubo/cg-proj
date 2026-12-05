// One-step cross-check against the CK-MPM authors' Python demo
// (fixture: tests/data/authors_crosscheck.csv, made by
// scripts/crosscheck/authors_python.py; method and results:
// docs/results/2026-12-05-authors-crosscheck/).
#include "sim/cpu_reference.hpp"

#include <doctest/doctest.h>
#include <glm/glm.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <map>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include "sim/particles.hpp"
#include "sim/sim_params.hpp"

using namespace ckmpm;

namespace {

struct Row {
  glm::dvec3 x0, v0, x1, v1;
  glm::dmat3 F1;
};

struct Fixture {
  std::map<std::string, double> header;
  // (case, kernel) -> rows in particle order.
  std::map<std::pair<std::string, std::string>, std::vector<Row>> runs;
};

Fixture load_fixture() {
  std::ifstream in(CKMPM_TEST_DATA_DIR "/authors_crosscheck.csv");
  REQUIRE(in.good());
  Fixture fx;
  std::string line;
  std::getline(in, line);  // "# key=value ..."
  std::istringstream head(line.substr(1));
  std::string kv;
  while (head >> kv) {
    const auto eq = kv.find('=');
    if (eq != std::string::npos && kv.substr(0, eq) != "demo_sha256") {
      fx.header[kv.substr(0, eq)] = std::stod(kv.substr(eq + 1));
    }
  }
  std::getline(in, line);  // column names
  while (std::getline(in, line)) {
    std::istringstream ss(line);
    std::string case_name;
    std::string kernel;
    std::string field;
    std::getline(ss, case_name, ',');
    std::getline(ss, kernel, ',');
    std::getline(ss, field, ',');  // particle index (rows are in order)
    std::vector<double> v;
    while (std::getline(ss, field, ',')) {
      v.push_back(std::stod(field));
    }
    REQUIRE(v.size() == 21);
    Row r{};
    r.x0 = {v[0], v[1], v[2]};
    r.v0 = {v[3], v[4], v[5]};
    r.x1 = {v[6], v[7], v[8]};
    r.v1 = {v[9], v[10], v[11]};
    for (int row = 0; row < 3; ++row) {
      for (int col = 0; col < 3; ++col) {
        r.F1[col][row] = v[12 + static_cast<size_t>((3 * row) + col)];
      }
    }
    fx.runs[{case_name, kernel}].push_back(r);
  }
  return fx;
}

struct MaxErrors {
  double x = 0.0;         // max |x - x_ref| / dx
  double v = 0.0;         // max |v - v_ref| / max |v_ref|
  double F = 0.0;         // max Frobenius |F - F_ref|
  double F_update = 0.0;  // max Frobenius |F_ref - I| (size of the update)
};

MaxErrors step_and_compare(const Fixture& fx, const std::string& case_name,
                           Kernel kernel) {
  const std::vector<Row>& rows =
      fx.runs.at({case_name, kernel == Kernel::Compact ? "ck" : "q"});
  SimParams params{};
  params.kernel = kernel;
  params.cells = static_cast<uint32_t>(fx.header.at("cells"));
  params.ppc = static_cast<uint32_t>(fx.header.at("ppc"));
  params.rho = fx.header.at("rho");
  params.gravity = {0.0, fx.header.at("gravity_y"), 0.0};
  params.dt_override = fx.header.at("dt");

  ParticleState state = ParticleState::with_count(rows.size());
  for (size_t p = 0; p < rows.size(); ++p) {
    state.x[p] = rows[p].x0;
    state.v[p] = rows[p].v0;
  }
  CpuReference ref(params);
  ref.step(state);
  REQUIRE(ref.last_clamp_count() == 0);

  const double dx = ref.derived().dx;
  double v_scale = 0.0;
  for (const Row& r : rows) {
    v_scale = std::max(v_scale, glm::length(r.v1));
  }
  MaxErrors e;
  for (size_t p = 0; p < rows.size(); ++p) {
    e.x = std::max(e.x, glm::length(state.x[p] - rows[p].x1) / dx);
    e.v = std::max(e.v, glm::length(state.v[p] - rows[p].v1) / v_scale);
    const glm::dmat3 d = state.F[p] - rows[p].F1;
    double fro = 0.0;
    for (int c = 0; c < 3; ++c) {
      fro += glm::dot(d[c], d[c]);
    }
    e.F = std::max(e.F, std::sqrt(fro));
    const glm::dmat3 u = rows[p].F1 - glm::dmat3(1.0);
    double fro_u = 0.0;
    for (int c = 0; c < 3; ++c) {
      fro_u += glm::dot(u[c], u[c]);
    }
    e.F_update = std::max(e.F_update, std::sqrt(fro_u));
  }
  MESSAGE(case_name, " ", std::string(kernel == Kernel::Compact ? "ck" : "q"),
          ": max |dx|/dx = ", e.x, ", max |dv|/|v| = ", e.v,
          ", max |dF|_F = ", e.F, ", max |F_ref - I|_F = ", e.F_update);
  return e;
}

}  // namespace

TEST_CASE("authors' CK-MPM Python demo: one step from F = I, C = 0") {
  const Fixture fx = load_fixture();
  REQUIRE(fx.runs.size() == 4);
  for (const char* case_name : {"affine", "nonlinear"}) {
    for (const Kernel kernel : {Kernel::Compact, Kernel::Quadratic}) {
      CAPTURE(case_name);
      CAPTURE(static_cast<int>(kernel));
      const MaxErrors e = step_and_compare(fx, case_name, kernel);
      // Same equations at F = I, C = 0: agreement to float64 rounding
      // (measured: x <= 9e-15 dx, v <= 7.3e-12 relative).
      CHECK(e.x < 1e-12);
      CHECK(e.v < 1e-10);
      // F: exact-gradient (authors) vs B D^-1 (ours) velocity gradient. Both
      // reproduce an affine grid field, but the PIC grid field of scattered
      // particles is not affine (measured gap: 6-11 % of |F - I|).
      CHECK(e.F < 0.5 * e.F_update);
    }
  }
}
