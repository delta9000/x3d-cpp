// splat_lod_test.cpp — the ADR-0121 splat hierarchy and its cut: merged
// moments, the pixel threshold, the shared budget and hostile values.
#include "SplatLod.hpp"
#include "Splats.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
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
    auto v = view(1e-6, budget);
    v.projection.m[0] = 0.005f; // 200 units to each side
    const auto cut = selectSplats(placements, v);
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

TEST_CASE("Splat LOD: the cut splits the first nodes by diameter, bounded by the parent's") {
  // The rule as a sort over all nodes, which is how a GPU takes the cut.
  std::uint32_t seed = 1;
  const auto random = [&] {
    seed = seed * 1664525 + 1013904223;
    return static_cast<float>(seed >> 8) / static_cast<float>(1 << 24);
  };
  for (int round = 0; round < 20; ++round) {
    CAPTURE(round);
    std::vector<MeshData> meshes(2);
    for (std::size_t j = 0; j < 2; ++j) {
      auto &s = meshes[j].splats.emplace();
      for (std::size_t i = 0; i < 60 + 7 * j; ++i) {
        meshes[j].positions.push_back({random() * 8 - 4, random() * 8 - 4, random() * 8 - 6});
        s.scales.push_back({random(), random(), random()});
        s.rotations.push_back({0, 0, 0, 1});
        s.opacities.push_back(random());
        s.sh.push_back({static_cast<float>(i), 0, 0});
      }
    }
    const SplatHierarchy trees[] = {SplatHierarchy(meshes[0]), SplatHierarchy(meshes[1])};
    const std::vector<SplatLodPlacement> placements{{&meshes[0], &trees[0]}, {&meshes[1], &trees[1]}};
    auto v = view(4, 0);
    v.projection.m[11] = -1;
    v.projection.m[15] = 0;
    struct Node {
      float size;
      std::size_t placement, index;
    };
    std::vector<Node> wide;
    for (std::size_t j = 0; j < 2; ++j) {
      const auto rows = splatLodRows(placements[j].world, v);
      std::vector<float> sizes(trees[j].leafCount(), INFINITY);
      for (std::size_t i = 1; i < sizes.size(); ++i) {
        const auto p = trees[j].centres()[i];
        const auto along = [&](const auto &row) { return row[0] * p.x + row[1] * p.y + row[2] * p.z + row[3]; };
        float size = along(rows.depth) > 0 ? trees[j].extents()[i] / along(rows.depth) : INFINITY;
        for (const auto &side : rows.sides)
          if (along(side) < -trees[j].reaches()[i]) size = 0;
        sizes[i] = std::min(size, sizes[i / 2]);
        if (sizes[i] > 4) wide.push_back({sizes[i], j, i});
      }
    }
    std::stable_sort(wide.begin(), wide.end(), [](const Node &a, const Node &b) { return a.size > b.size; });
    for (std::size_t budget : {2, 3, 20, 64, 200}) {
      CAPTURE(budget);
      v.budget = budget;
      const auto cut = selectSplats(placements, v);
      const std::size_t splits = std::min(budget - 2, wide.size());
      for (std::size_t j = 0; j < 2; ++j) {
        const std::size_t n = trees[j].leafCount();
        std::vector<bool> split(2 * n);
        for (std::size_t k = 0; k < splits; ++k)
          if (wide[k].placement == j) split[wide[k].index] = true;
        std::vector<SFVec3f> expected;
        for (std::size_t i = 1; i < 2 * n; ++i)
          if (!split[i] && (i == 1 || split[i / 2]))
            expected.push_back(i < n ? trees[j].centres()[i] : meshes[j].positions[trees[j].leaf(i - n)]);
        CHECK(cut[j]->positions == expected);
      }
    }
  }
}

TEST_CASE("Splat LOD: the budget goes to what the view holds") {
  // The eye stands between two rows of splats and looks at one of them.
  MeshData mesh;
  auto &s = mesh.splats.emplace();
  for (std::size_t i = 0; i < 64; ++i) {
    mesh.positions.push_back({static_cast<float>(i % 32) / 32 - 0.5f, 0, i < 32 ? 10.0f : -10.0f});
    s.scales.push_back({0.01f, 0.01f, 0.01f});
    s.rotations.push_back({0, 0, 0, 1});
    s.opacities.push_back(1);
    s.sh.push_back({static_cast<float>(i), 0, 0});
  }
  const SplatHierarchy tree(mesh);
  const SplatLodPlacement placement{&mesh, &tree};
  auto v = view(1e-3, 40);
  v.projection.m[11] = -1;
  v.projection.m[15] = 0;
  const auto cut = *selectSplats({&placement, 1}, v)[0];
  CHECK(std::count_if(cut.positions.begin(), cut.positions.end(), [](const auto &p) { return p.z < 0; }) == 32);
  CHECK(cut.positions.size() == 33); // the row behind stays one splat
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
  auto v = view(1e-3, 16);
  v.projection.m[0] = 0.01f;
  CHECK(selectSplats({&placement, 1}, v)[0]->splats->count() == 16);
  v.budget = 100;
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
