// splat_lod_test.cpp — the ADR-0121 splat hierarchy and its cut: merged
// moments, the pixel threshold, the shared budget and hostile values.
#include "SplatLod.hpp"
#include "Splats.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <stdexcept>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {

MeshData twoSplats() {
  MeshData mesh;
  mesh.positions = {{-1, 0, -10}, {1, 0, -10}};
  auto &s = mesh.splats.emplace();
  s.scales.assign(2, {1, 1, 1});
  s.opacities = {0.25f, 0.75f};
  s.rotations.assign(2, {0, 0, 0, 1});
  s.sh = {{1, 0, 0}, {0, 1, 0}};
  return mesh;
}

MeshData splatRow(std::size_t n, float x) {
  MeshData mesh;
  auto &s = mesh.splats.emplace();
  for (std::size_t i = 0; i < n; ++i) {
    mesh.positions.push_back({x + static_cast<float>(i), 0, -10});
    s.scales.push_back({0.1f, 0.2f, 0.3f});
    s.rotations.push_back({0, 0, 0, 1});
    s.opacities.push_back(0.5f);
    s.sh.push_back({static_cast<float>(i), 0, 0});
  }
  return mesh;
}

SplatLodView view(double pixels, std::size_t budget) {
  SplatLodView v;
  v.width = v.height = 128;
  v.pixels = pixels;
  v.budget = budget;
  return v;
}

} // namespace

TEST_CASE("Splat LOD: a parent keeps the weighted moments and colour of its children") {
  const auto mesh = twoSplats();
  const SplatHierarchy tree(mesh);
  const SplatLodPlacement placement{&mesh, &tree};
  const auto fine = selectSplats({&placement, 1}, view(1, 2));
  REQUIRE(fine.size() == 1);
  CHECK(fine[0]->splats->count() == 2);

  const auto cut = selectSplats({&placement, 1}, view(150, 2));
  const auto &parent = *cut[0]->splats;
  REQUIRE(parent.count() == 1);
  CHECK(cut[0]->positions[0].x == 0.5f);
  CHECK(parent.sh[0].y == 0.75f);
  CHECK(parent.scales[0].x == doctest::Approx(std::sqrt(1.75)));
  CHECK(parent.scales[0].y == 1);
  CHECK(parent.scales[0].z == 1);
  CHECK(parent.opacities[0] == 0.8f);
}

TEST_CASE("Splat LOD: a merged covariance is diagonalised into axes and a rotation") {
  // 45 degrees about z. Swapping x/y and doubling the axes gives covariances
  // (5,4,0,5,0,4) and (20,-16,0,20,0,16), area ratio 1:4.
  MeshData mesh;
  mesh.positions = {{0, 0, 0}, {4, 8, 12}};
  auto &s = mesh.splats.emplace();
  s.scales = {{3, 1, 2}, {2, 6, 4}};
  s.rotations.assign(2, {0, 0, 0.38268343f, 0.92387953f});
  s.opacities = {0.5f, 0.375f};
  s.sh.resize(2);
  const SplatHierarchy tree(mesh);
  const auto p = tree.centres()[1];
  CHECK(p.x == 3);
  CHECK(p.y == 6);
  CHECK(p.z == 9);
  // Add 3/16 times the outer product of (4,8,12) to the 1:3 mixture.
  const double expected[] = {19.25, -5, 9, 28.25, 18, 40};
  const auto c = splatCovariance(tree.parents(), 1);
  for (std::size_t i = 0; i < 6; ++i) CHECK(c[i] == doctest::Approx(expected[i]).epsilon(1e-6));
}

TEST_CASE("Splat LOD: the diameter follows the projection and the placement") {
  const auto mesh = twoSplats();
  const SplatHierarchy tree(mesh);
  SplatLodPlacement placement{&mesh, &tree};
  auto v = view(15, 2);
  v.projection.m[11] = -1;
  v.projection.m[15] = 0;
  CHECK(selectSplats({&placement, 1}, v)[0]->splats->count() == 1);
  placement.world.m[14] = 5;
  CHECK(selectSplats({&placement, 1}, v)[0]->splats->count() == 2);
}

TEST_CASE("Splat LOD: placements share the budget and keep their order") {
  const auto a = splatRow(40, 0), b = splatRow(7, 100);
  const MeshData none = splatRow(0, 0);
  const SplatHierarchy treeA(a), treeB(b), treeNone(none);
  const std::vector<SplatLodPlacement> placements{{&a, &treeA}, {&none, &treeNone}, {&b, &treeB}};
  for (std::size_t budget : {0, 1, 2, 10, 46, 47, 1000}) {
    CAPTURE(budget);
    const auto cut = selectSplats(placements, view(1e-6, budget));
    REQUIRE(cut.size() == 3);
    CHECK(cut[1]->splats->count() == 0);
    CHECK(cut[0]->splats->count() + cut[2]->splats->count() == std::min<std::size_t>(budget, 47));
    CHECK((cut[2]->splats->count() > 0) == (budget > 1));
    for (const auto &mesh : cut) {
      const auto &s = *mesh->splats;
      CHECK(mesh->positions.size() == s.count());
      CHECK(s.scales.size() == s.count());
      CHECK(s.rotations.size() == s.count());
      CHECK(s.sh.size() == s.count() * s.coefficientsPerSplat());
    }
    if (budget < 47) continue;
    // Every authored splat, whatever the order.
    std::vector<float> reds;
    for (const auto &c : cut[0]->splats->sh) reds.push_back(c.x);
    std::sort(reds.begin(), reds.end());
    for (std::size_t i = 0; i < reds.size(); ++i) CHECK(reds[i] == static_cast<float>(i));
  }
}

TEST_CASE("Splat LOD: values that are not finite keep the cut within its budget") {
  const float inf = std::numeric_limits<float>::infinity(), nan = std::numeric_limits<float>::quiet_NaN();
  auto mesh = splatRow(40, 0);
  mesh.positions[1].x = inf;
  mesh.positions[2].x = -inf;
  mesh.positions[3].x = 3e38f;
  mesh.positions[4].x = -3e38f;
  mesh.positions[5].y = nan;
  mesh.splats->scales[6].x = inf;
  mesh.splats->rotations[7].w = nan;
  mesh.splats->opacities[8] = nan;
  const SplatHierarchy tree(mesh);
  const SplatLodPlacement placement{&mesh, &tree};
  CHECK(selectSplats({&placement, 1}, view(1, 16))[0]->splats->count() == 16);
  auto v = view(1, 100);
  v.view.m[0] = nan;
  CHECK(selectSplats({&placement, 1}, v)[0]->splats->count() <= 40);
}

TEST_CASE("Splat LOD: arrays, thresholds and hierarchies that do not fit are refused") {
  auto mesh = twoSplats();
  const SplatHierarchy tree(mesh);
  const SplatLodPlacement placement{&mesh, &tree};
  for (double pixels : {0.0, -1.0, std::numeric_limits<double>::infinity(),
                        std::numeric_limits<double>::quiet_NaN()})
    CHECK_THROWS_AS(selectSplats({&placement, 1}, view(pixels, 2)), std::invalid_argument);
  const auto row = splatRow(3, 0);
  const SplatLodPlacement other{&row, &tree};
  CHECK_THROWS_AS(selectSplats({&other, 1}, view(1, 2)), std::invalid_argument);
  mesh.splats->sh.pop_back();
  CHECK_THROWS_AS(SplatHierarchy{mesh}, std::invalid_argument);
  CHECK_THROWS_AS(SplatHierarchy{MeshData{}}, std::invalid_argument);
}
