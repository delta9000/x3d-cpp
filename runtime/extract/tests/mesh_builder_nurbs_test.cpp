// mesh_builder_nurbs_test.cpp — NurbsCurve/NurbsPatchSurface -> MeshData.
#include "GeoFrame.hpp"
#include "MeshBuilder.hpp"
#include "SceneExtractor.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/NurbsSet.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include <algorithm>
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime::extract;
using x3d::test::setF;

TEST_CASE("nurbs_curve_arm_emits_lines") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{0,0,0},{1,0,0},{1,1,0},{2,1,0}}));
  auto curve = createX3DNode("NurbsCurve");
  setF(curve, "controlPoint", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(curve, "order", std::any(SFInt32{3}));
  setF(curve, "tessellation", std::any(SFInt32{8})); // 8 segments => 9 sample points
  bool rec = false;
  auto mesh = buildLocalMesh(curve.get(), x3d::runtime::geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK(rec);
  CHECK(mesh.topology == Topology::Lines);
  CHECK(mesh.solid == false);
  // 9 samples => 8 segments, each starting where the last one ends
  CHECK(mesh.positions.size() == 9);
  CHECK(mesh.indices.size() == 16);
}

TEST_CASE("nurbs_curve_recognized_oracle") {
  CHECK(recognizedGeometryType("NurbsCurve"));
}

TEST_CASE("nurbs_curve_degenerate_recognized_but_empty") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{0,0,0}})); // 1 pt < order
  auto curve = createX3DNode("NurbsCurve");
  setF(curve, "controlPoint", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(curve, "order", std::any(SFInt32{3}));
  bool rec = false;
  auto mesh = buildLocalMesh(curve.get(), x3d::runtime::geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK(rec);                      // recognized type...
  CHECK(mesh.positions.empty());   // ...but legitimately empty
}

TEST_CASE("nurbs_patch_arm_emits_triangles") {
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{
      {0,0,0},{1,0,0},{2,0,0},
      {0,1,1},{1,1,2},{2,1,1},
      {0,2,0},{1,2,0},{2,2,0}}));
  auto patch = createX3DNode("NurbsPatchSurface");
  setF(patch, "controlPoint", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(patch, "uDimension", std::any(SFInt32{3}));
  setF(patch, "vDimension", std::any(SFInt32{3}));
  setF(patch, "uOrder", std::any(SFInt32{3}));
  setF(patch, "vOrder", std::any(SFInt32{3}));
  setF(patch, "uTessellation", std::any(SFInt32{4}));
  setF(patch, "vTessellation", std::any(SFInt32{4}));
  bool rec = false;
  auto mesh = buildLocalMesh(patch.get(), x3d::runtime::geo::builtinProjection(), MeshBuildOptions{}, &rec);
  CHECK(rec);
  CHECK(mesh.topology == Topology::Triangles);
  CHECK(mesh.hasNormals);
  // 4x4 cells * 2 tris * 3 verts = 96 expanded positions
  CHECK(mesh.positions.size() == 96);
  CHECK(mesh.normals.size() == 96);
  CHECK(mesh.texcoords.size() == 96);
}

TEST_CASE("nurbs_patch_recognized_oracle") {
  CHECK(recognizedGeometryType("NurbsPatchSurface"));
}

namespace {
std::shared_ptr<X3DNode> flatPatch(float x0, int uTess, int vTess) {
  auto coord = createX3DNode("Coordinate");
  std::vector<SFVec3f> pts;
  for (int v = 0; v < 3; ++v)
    for (int u = 0; u < 3; ++u) pts.push_back({x0 + float(u), float(v), 0.0f});
  setF(coord, "point", std::any(pts));
  auto patch = createX3DNode("NurbsPatchSurface");
  setF(patch, "controlPoint", std::any(std::shared_ptr<X3DNode>(coord)));
  setF(patch, "uDimension", std::any(SFInt32{3}));
  setF(patch, "vDimension", std::any(SFInt32{3}));
  setF(patch, "uTessellation", std::any(SFInt32{uTess}));
  setF(patch, "vTessellation", std::any(SFInt32{vTess}));
  return patch;
}
} // namespace

// §27.4.8: a NurbsSet tessellates its surfaces as a unit, scaled by
// tessellationScale: every member uses the widest member count, times the scale.
TEST_CASE("nurbs_set_tessellation_scale_and_shared_count") {
  auto a = flatPatch(0.0f, 4, 4);
  auto b = flatPatch(2.0f, 2, 6);
  auto set = std::make_shared<NurbsSet>();
  setF(set, "geometry", std::any(MFNode{a, b}));
  CHECK(nurbsSetSegments(*set) == 6);
  setF(set, "tessellationScale", std::any(SFFloat{1.5f}));
  CHECK(nurbsSetSegments(*set) == 9);
  CHECK(nurbsSetSegments(*a) == 0);

  MeshBuildOptions opt;
  opt.nurbsSet = set.get();
  const auto &proj = x3d::runtime::geo::builtinProjection();
  // 9x9 cells * 2 tris * 3 corners for both members.
  CHECK(buildLocalMesh(a.get(), proj, opt).positions.size() == 486);
  CHECK(buildLocalMesh(b.get(), proj, opt).positions.size() == 486);
  CHECK(buildLocalMesh(b.get(), proj, MeshBuildOptions{}).positions.size() == 2 * 6 * 6);

  // The extractor finds the set in the scene and applies it to Shapes that
  // draw its members; a surface outside every set keeps its own count.
  using namespace x3d::runtime;
  auto c = flatPatch(4.0f, 4, 4);
  Scene scene;
  for (const auto &geom : {a, b, c}) {
    auto shape = createX3DNode("Shape");
    setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(geom)));
    scene.addRootNode(shape);
  }
  scene.addRootNode(set);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  REQUIRE(snap.added.size() == 3);
  std::vector<std::size_t> sizes;
  sizes.reserve(snap.added.size());
  for (auto id : snap.added) sizes.push_back(ex.item(id).mesh->positions.size());
  std::sort(sizes.begin(), sizes.end());
  CHECK(sizes == std::vector<std::size_t>{96, 486, 486});

  // addGeometry and removeGeometry edit the list, and the surfaces follow.
  const auto drawn = [&](const std::shared_ptr<X3DNode> &geom) {
    for (auto id : snap.added)
      if (ex.item(id).geometry.node == geom.get()) return ex.item(id).mesh->positions.size();
    return std::size_t{0};
  };
  ctx.postEvent(set.get(), "addGeometry", std::any(MFNode{c, a}));
  ctx.tick(1);
  ex.delta();
  CHECK(set->getGeometry() == MFNode{a, b, c});
  CHECK(drawn(c) == 486);
  ctx.postEvent(set.get(), "removeGeometry", std::any(MFNode{b}));
  ctx.tick(2);
  ex.delta();
  CHECK(set->getGeometry() == MFNode{a, c});
  CHECK(drawn(a) == 216); // 4 * 1.5 = 6 steps
  CHECK(drawn(b) == 2 * 6 * 6);
}
