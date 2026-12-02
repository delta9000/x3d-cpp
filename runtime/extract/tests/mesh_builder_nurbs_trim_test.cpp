#include "GeometryBounds.hpp"
#include "MeshBuilder.hpp"
#include "SceneExtractor.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <numbers>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;

namespace {

SFNode patch(const char *type = "NurbsTrimmedSurface") {
  auto result = createX3DNode(type);
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", MFVec3f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}});
  setF(result, "controlPoint", coord);
  setF(result, "uDimension", SFInt32{2});
  setF(result, "vDimension", SFInt32{2});
  setF(result, "uOrder", SFInt32{2});
  setF(result, "vOrder", SFInt32{2});
  return result;
}

SFNode polyline(MFVec2d points) {
  auto node = createX3DNode("ContourPolyline2D");
  setF(node, "controlPoint", std::move(points));
  return node;
}

SFNode contour(MFNode segments) {
  auto node = createX3DNode("Contour2D");
  setF(node, "children", std::move(segments));
  return node;
}

SFNode outer() {
  return contour({polyline({{0, 0}, {1, 0}, {1, 1}, {0, 1}, {0, 0}})});
}

double meshArea(const MeshData &mesh) {
  REQUIRE(mesh.indices.size() % 3 == 0);
  double area = 0;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3) {
    const auto a = mesh.positions.at(mesh.indices[i]);
    const auto b = mesh.positions.at(mesh.indices[i + 1]);
    const auto c = mesh.positions.at(mesh.indices[i + 2]);
    const double cross = (double(b.x) - a.x) * (double(c.y) - a.y) -
                         (double(b.y) - a.y) * (double(c.x) - a.x);
    CHECK(cross >= 0);
    area += cross / 2;
  }
  return area;
}

} // namespace

TEST_CASE(
    "nurbs_trimmed_square_hole_uses_segments_grid_and_texture_coordinates") {
  auto node = patch();
  auto hole = contour(
      {polyline({{0.25, 0.25}, {0.25, 0.75}, {0.5, 0.75}}),
       polyline({{0.5, 0.75}, {0.75, 0.75}, {0.75, 0.25}, {0.25, 0.25}})});
  setF(node, "trimmingContour", MFNode{hole, outer()});
  setF(node, "uTessellation", SFInt32{-3}); // two control points, six segments
  setF(node, "solid", false);
  const auto tex = createX3DNode("TextureCoordinate");
  setF(tex, "point", MFVec2f{{1, 2}, {3, 2}, {1, 5}, {3, 5}});
  setF(node, "texCoord", tex);

  bool recognized = false;
  const auto mesh =
      buildLocalMesh(node.get(), geo::builtinProjection(), {}, &recognized);
  CHECK(recognized);
  CHECK(mesh.topology == Topology::Triangles);
  CHECK(mesh.hasNormals);
  CHECK(mesh.ccw);
  CHECK_FALSE(mesh.solid);
  REQUIRE(mesh.normals.size() == mesh.positions.size());
  REQUIRE(mesh.texcoords.size() == mesh.positions.size());
  CHECK(meshArea(mesh) == doctest::Approx(0.75).epsilon(1e-6));
  for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
    const auto p = mesh.positions[i];
    CHECK_FALSE((0.25f < p.x && p.x < 0.75f && 0.25f < p.y && p.y < 0.75f));
    CHECK(mesh.normals[i] == SFVec3f{0, 0, 1});
    CHECK(mesh.texcoords[i].x == doctest::Approx(1 + 2 * p.x));
    CHECK(mesh.texcoords[i].y == doctest::Approx(2 + 3 * p.y));
  }
  CHECK(std::ranges::find(mesh.positions, SFVec3f{1.0f / 6, 0.5f, 0}) !=
        mesh.positions.end());
  const auto bounds = localGeometryBounds(node.get(), geo::builtinProjection());
  CHECK_FALSE(bounds.empty);
  CHECK(bounds.min == SFVec3f{0, 0, 0});
  CHECK(bounds.max == SFVec3f{1, 1, 0});
}

TEST_CASE("nurbs_trimmed_bounds_cover_premultiplied_control_points") {
  const auto node = patch();
  setF(node, "weight", MFDouble{0.5, 0.5, 0.5, 0.5});
  const auto bounds = localGeometryBounds(node.get(), geo::builtinProjection());
  CHECK(bounds.min == SFVec3f{0, 0, 0});
  CHECK(bounds.max == SFVec3f{2, 2, 0});
}

TEST_CASE("nurbs_trimmed_rational_circle_uses_curve_and_surface_tessellation") {
  auto node = patch();
  constexpr double r = 0.3;
  const double q = std::sqrt(0.5);
  const MFDouble weights{1, q, 1, q, 1, q, 1, q, 1};
  MFVec2d cp{{r, 0},  {r, -r}, {0, -r}, {-r, -r}, {-r, 0},
             {-r, r}, {0, r},  {r, r},  {r, 0}};
  for (std::size_t i = 0; i < cp.size(); ++i) {
    cp[i].x = (cp[i].x + 0.5) * weights[i];
    cp[i].y = (cp[i].y + 0.5) * weights[i];
  }
  auto circle = createX3DNode("NurbsCurve2D");
  setF(circle, "controlPoint", cp);
  setF(circle, "weight", weights);
  setF(circle, "knot", MFDouble{0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 4});
  setF(node, "trimmingContour", MFNode{contour({circle})});
  const auto coarse = buildLocalMesh(node.get(), geo::builtinProjection());
  setF(node, "uTessellation", SFInt32{84});
  setF(node, "vTessellation", SFInt32{32});
  const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
  const double expected = 1 - std::numbers::pi * r * r;
  CHECK(meshArea(mesh) == doctest::Approx(expected).epsilon(5e-4));
  CHECK(std::abs(meshArea(mesh) - expected) <
        std::abs(meshArea(coarse) - expected));
  REQUIRE(mesh.texcoords.size() == mesh.positions.size());
  for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
    const auto p = mesh.positions[i];
    CHECK(std::hypot(p.x - 0.5, p.y - 0.5) >= r - 3e-4);
    CHECK(mesh.texcoords[i] == SFVec2f{p.x, p.y});
  }
  setF(circle, "tessellation", SFInt32{168});
  const auto finerCurve = buildLocalMesh(node.get(), geo::builtinProjection());
  CHECK(std::abs(meshArea(finerCurve) - expected) <
        std::abs(meshArea(mesh) - expected));
}

TEST_CASE("nurbs_trimmed_winding_keeps_nested_island_and_discards_exterior") {
  auto node = patch();
  auto shell = contour({polyline({{0.125, 0.125},
                                  {0.875, 0.125},
                                  {0.875, 0.875},
                                  {0.125, 0.875},
                                  {0.125, 0.125}})});
  auto hole = contour({polyline(
      {{0.25, 0.25}, {0.25, 0.75}, {0.75, 0.75}, {0.75, 0.25}, {0.25, 0.25}})});
  auto island = contour({polyline({{0.375, 0.375},
                                   {0.625, 0.375},
                                   {0.625, 0.625},
                                   {0.375, 0.625},
                                   {0.375, 0.375}})});
  setF(node, "trimmingContour", MFNode{island, hole, shell});
  const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
  CHECK(meshArea(mesh) == doctest::Approx(0.375).epsilon(1e-6));
  for (const auto p : mesh.positions) {
    CHECK(p.x >= 0.125f);
    CHECK(p.x <= 0.875f);
    CHECK(p.y >= 0.125f);
    CHECK(p.y <= 0.875f);
  }
  setF(node, "trimmingContour",
       MFNode{contour({polyline({{2, 0}, {3, 0}, {3, 1}, {2, 1}, {2, 0}})})});
  CHECK(buildLocalMesh(node.get(), geo::builtinProjection()).indices.empty());
}

TEST_CASE(
    "nurbs_trimmed_without_contours_matches_patch_with_rational_texture_net") {
  auto node = patch();
  auto untrimmed = patch("NurbsPatchSurface");
  auto texture = createX3DNode("NurbsTextureCoordinate");
  for (const auto *field : {"uOrder", "vOrder", "uDimension", "vDimension"})
    setF(texture, field, SFInt32{2});
  setF(texture, "uKnot", MFDouble{5, 5, 8, 8});
  setF(texture, "vKnot", MFDouble{-1, -1, 1, 1});
  setF(texture, "controlPoint", MFVec2f{{0, 0}, {4, 0}, {0, 1}, {4, 2}});
  setF(texture, "weight", MFDouble{1, 2, 1, 2});
  setF(node, "texCoord", texture);
  setF(untrimmed, "texCoord", texture);
  const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
  const auto reference =
      buildLocalMesh(untrimmed.get(), geo::builtinProjection());
  REQUIRE_FALSE(mesh.positions.empty());
  CHECK(mesh.positions == reference.positions);
  CHECK(mesh.normals == reference.normals);
  CHECK(mesh.indices == reference.indices);
  CHECK(mesh.texcoords == reference.texcoords);
  REQUIRE(mesh.texcoords.size() == mesh.positions.size());
  for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
    const auto p = mesh.positions[i];
    CHECK(mesh.texcoords[i].x == doctest::Approx(4.0 * p.x / (1.0 + p.x)));
    CHECK(mesh.texcoords[i].y == doctest::Approx(p.y));
  }
}

TEST_CASE("nurbs_trimmed_fixture_extracts_and_updates_after_contour_events") {
  std::ifstream input(X3D_NURBS_FIXTURE_DIR "/trimmed-surface.x3d");
  REQUIRE(input.good());
  const std::string xml{std::istreambuf_iterator<char>(input), {}};
  auto doc = x3d::codec::parseDocument(xml, x3d::codec::Encoding::XML);
  auto &scene = doc.scene;
  const auto node = scene.resolve("Patch"), hole = scene.resolve("Hole"),
             segment = scene.resolve("HoleSegment");
  REQUIRE(node);
  REQUIRE(hole);
  REQUIRE(segment);

  auto mirror = patch();
  X3DExecutionContext context;
  context.buildSceneGraph(scene);
  context.addRoute({node.get(), "trimmingContour_changed"},
                   {mirror.get(), "set_trimmingContour"});
  SceneExtractor extractor(context, scene);
  auto snapshot = extractor.fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  auto id = snapshot.added.front();
  CHECK(meshArea(*extractor.item(id).mesh) == doctest::Approx(0.75));
  CHECK(extractor.sceneWorldBounds().min == SFVec3f{0, 0, 0});
  CHECK(extractor.sceneWorldBounds().max == SFVec3f{1, 1, 0});
  const Ray across{SFVec3f{0.6f, 0.6f, 1}, SFVec3f{0, 0, -1}};
  CHECK_FALSE(context.pick(across).hit);

  // Change only a segment field. The geometry and pick caches depend on it.
  context.postEvent(segment.get(), "controlPoint",
                    MFVec2d{{2.5, 11}, {2.5, 12}, {3, 12}, {3, 11}, {2.5, 11}});
  context.tick(1);
  const auto edited = extractor.delta();
  REQUIRE(edited.updatedGeometry == std::vector<RenderItemId>{id});
  CHECK(meshArea(*extractor.item(id).mesh) == doctest::Approx(0.9375));
  CHECK(context.pick(across).hit);

  context.postEvent(node.get(), "removeTrimmingContour", MFNode{hole});
  context.tick(2);
  auto removed = extractor.delta();
  REQUIRE(removed.added.size() == 1);
  CHECK(meshArea(*extractor.item(removed.added.front()).mesh) ==
        doctest::Approx(1));
  CHECK(geombounds::getField<MFNode>(*mirror, "trimmingContour", {}).size() ==
        1);

  context.postEvent(node.get(), "addTrimmingContour", MFNode{hole, hole});
  context.tick(3);
  auto added = extractor.delta();
  REQUIRE(added.added.size() == 1);
  CHECK(geombounds::getField<MFNode>(*node, "trimmingContour", {}).size() == 2);
  CHECK(geombounds::getField<MFNode>(*mirror, "trimmingContour", {}).size() ==
        2);
  CHECK(meshArea(*extractor.item(added.added.front()).mesh) ==
        doctest::Approx(0.9375));

  // A valid trim entirely outside the knot domain also removes the picking
  // surface, even though its conservative control-point bounds still exist.
  auto outside =
      contour({polyline({{5, 10}, {6, 10}, {6, 14}, {5, 14}, {5, 10}})});
  context.postEvent(node.get(), "trimmingContour", MFNode{outside});
  context.tick(4);
  const auto clipped = extractor.delta();
  CHECK(clipped.added.empty());
  CHECK(clipped.removed.size() == 1);
  CHECK_FALSE(context.pick(across).hit);
}
