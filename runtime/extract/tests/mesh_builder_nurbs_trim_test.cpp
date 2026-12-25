#include "GeoFrame.hpp"
#include "GeometryBounds.hpp"
#include "GeometryFields.hpp"
#include "MeshBuilder.hpp"
#include "PickSystem.hpp"
#include "SceneExtractor.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include "x3d/nodes/NurbsTrimmedSurface.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <limits>
#include <numbers>
#include <set>
#include <utility>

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
    CHECK(cross > 0);
    area += cross / 2;
  }
  return area;
}

// The length of the edges that only one triangle has, the mesh's outline.
double outlineLength(const MeshData &mesh) {
  std::set<std::pair<std::uint32_t, std::uint32_t>> edges;
  for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
    for (std::size_t k = 0; k < 3; ++k)
      edges.emplace(mesh.indices[i + k], mesh.indices[i + (k + 1) % 3]);
  double length = 0;
  for (const auto &[from, to] : edges) {
    if (edges.contains({to, from}))
      continue;
    const auto a = mesh.positions.at(from), b = mesh.positions.at(to);
    length += std::hypot(b.x - a.x, b.y - a.y);
  }
  return length;
}

} // namespace

TEST_CASE("nurbs_trim_points_a_rounding_apart_leave_no_gap") {
  // Each corner of the hole is one step of a double off its neighbours' line.
  const auto up = [](double x) { return std::nextafter(x, 1.0); };
  const auto down = [](double x) { return std::nextafter(x, 0.0); };
  const auto shell = contour({polyline({{0.125, 0.125},
                                        {0.875, 0.125},
                                        {0.875, 0.875},
                                        {0.125, 0.875},
                                        {0.125, 0.125}})});
  for (const bool swap : {false, true}) {
    CAPTURE(swap);
    MFVec2d corners{{up(0.25), 0.375},
                    {0.25, up(0.625)},
                    {0.75, down(0.625)},
                    {down(0.75), up(0.375)},
                    {up(0.25), 0.375}};
    if (swap) {
      for (auto &p : corners)
        std::swap(p.x, p.y);
      std::ranges::reverse(corners);
    }
    auto node = patch();
    setF(node, "trimmingContour", MFNode{shell, contour({polyline(corners)})});
    for (const int steps : {1, 4, 8}) {
      CAPTURE(steps);
      setF(node, "uTessellation", SFInt32{steps});
      setF(node, "vTessellation", SFInt32{steps});
      const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
      CHECK(meshArea(mesh) == doctest::Approx(0.4375).epsilon(1e-6));
      CHECK(outlineLength(mesh) == doctest::Approx(4.5).epsilon(1e-6));
    }
  }
}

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
  auto node = patch();
  SUBCASE("trimmed") { setF(node, "trimmingContour", MFNode{outer()}); }
  SUBCASE("untrimmed patch") { node = patch("NurbsPatchSurface"); }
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
  REQUIRE(extractor.item(id).mesh);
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

TEST_CASE("nurbs_trimmed_ignores_invalid_segments_and_retains_other_contours") {
  auto node = patch();
  const auto keep = contour({polyline({{0, 0}, {1, 0}, {0, 1}, {0, 0}})});
  SFNode invalid;
  SUBCASE("open") {
    invalid = contour({polyline({{0, 0}, {1, 0}, {1, 1}, {0, 1}})});
  }
  SUBCASE("disconnected but ending at the starting point") {
    invalid = contour(
        {polyline({{0, 0}, {1, 0}}), polyline({{1, 1}, {0, 1}, {0, 0}})});
  }
  SUBCASE("unusable typed child") {
    invalid = contour({createX3DNode("NurbsPatchSurface")});
  }
  SUBCASE("nonfinite component") {
    invalid = contour({polyline({{0, 0},
                                 {1, 0},
                                 {1, std::numeric_limits<double>::infinity()},
                                 {0, 0}})});
  }
  SUBCASE("collinear") {
    invalid = contour({polyline({{0, 0}, {1, 0}, {2, 0}, {0, 0}})});
  }
  setF(node, "trimmingContour", MFNode{invalid});
  const auto reference = buildLocalMesh(patch("NurbsPatchSurface").get(),
                                        geo::builtinProjection());
  CHECK(buildLocalMesh(node.get(), geo::builtinProjection()).positions ==
        reference.positions);
  setF(node, "trimmingContour", MFNode{invalid, keep});
  const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
  CHECK(meshArea(mesh) == doctest::Approx(0.5));
}

TEST_CASE("nurbs_trimmed_invalid_surface_is_recognized_and_empty") {
  auto node = patch();
  SUBCASE("short net") { setF(node, "uDimension", SFInt32{3}); }
  SUBCASE("surplus control point") {
    setF(geombounds::getNode(*node, "controlPoint"), "point", MFVec3f(5));
  }
  SUBCASE("invalid order") { setF(node, "vOrder", SFInt32{1}); }
  SUBCASE("dimensions cannot overflow into a valid net") {
    setF(node, "uDimension", SFInt32{65536});
    setF(node, "vDimension", SFInt32{65536});
  }
  SUBCASE("decreasing knots") { setF(node, "uKnot", MFDouble{0, 1, 0, 1}); }
  SUBCASE("empty active interval") { setF(node, "vKnot", MFDouble(4, 1)); }
  SUBCASE("zero weight") { setF(node, "weight", MFDouble{1, 1, 0, 1}); }
  SUBCASE("dehomogenized coordinates exceed float storage") {
    setF(node, "weight", MFDouble(4, 1e-100));
  }
  SUBCASE("nonfinite control point") {
    MFVec3f points(4);
    points[3].x = std::numeric_limits<float>::quiet_NaN();
    setF(geombounds::getNode(*node, "controlPoint"), "point", points);
  }
  bool recognized = false;
  const auto mesh =
      buildLocalMesh(node.get(), geo::builtinProjection(), {}, &recognized);
  CHECK(recognized);
  CHECK(mesh.positions.empty());
  CHECK(mesh.indices.empty());
}

TEST_CASE("nurbs_trimmed_closed_flags_ignore_distinct_boundary_points") {
  auto node = patch();
  setF(node, "uClosed", true);
  setF(node, "vClosed", true);
  setF(node, "trimmingContour", MFNode{outer()});
  CHECK(meshArea(buildLocalMesh(node.get(), geo::builtinProjection())) ==
        doctest::Approx(1));

  auto curve = createX3DNode("NurbsCurve2D");
  setF(curve, "order", SFInt32{2});
  setF(curve, "closed", true);
  setF(curve, "controlPoint", MFVec2d{{0, 0}, {0.5, 0}, {0.5, 1}});
  setF(node, "trimmingContour", MFNode{contour({curve})});
  CHECK(meshArea(buildLocalMesh(node.get(), geo::builtinProjection())) ==
        doctest::Approx(1));
  setF(curve, "controlPoint", MFVec2d{{0, 0}, {0.5, 0}, {0.5, 1}, {0, 0}});
  CHECK(meshArea(buildLocalMesh(node.get(), geo::builtinProjection())) ==
        doctest::Approx(0.25));
}

TEST_CASE("nurbs_trimmed_samples_curved_patch_normals_at_trim_vertices") {
  auto node = patch();
  setF(geombounds::getNode(*node, "controlPoint"), "point",
       MFVec3f{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 1}});
  // P(u,v)=(u,v,uv), with a knot scale small enough to overflow a float
  // derivative.
  constexpr double k = 1e-30;
  setF(node, "uKnot", MFDouble{0, 0, k, k});
  setF(node, "vKnot", MFDouble{0, 0, k, k});
  setF(node, "trimmingContour",
       MFNode{contour({polyline({{0, 0}, {0.6 * k, 0}, {0, k}, {0, 0}})})});
  const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
  CHECK(meshArea(mesh) == doctest::Approx(0.3));
  REQUIRE(mesh.normals.size() == mesh.positions.size());
  for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
    const auto p = mesh.positions[i], n = mesh.normals[i];
    CHECK(p.z == doctest::Approx(p.x * p.y));
    const double length = std::hypot(double(p.y), double(p.x), 1.0);
    CHECK(n.x == doctest::Approx(-p.y / length));
    CHECK(n.y == doctest::Approx(-p.x / length));
    CHECK(n.z == doctest::Approx(1.0 / length));
  }
}

TEST_CASE("nurbs_periodic_patch_preserves_explicit_texture_seam") {
  auto node = patch();
  auto tex = createX3DNode("TextureCoordinate");
  MFVec3f positions;
  MFVec2f uv;
  for (float z : {0.f, 1.f}) {
    for (SFVec2f p : MFVec2f{{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 0}})
      positions.push_back({p.x, p.y, z});
    for (int i = 0; i < 5; ++i)
      uv.push_back({float(i), z});
  }
  setF(geombounds::getNode(*node, "controlPoint"), "point", positions);
  setF(tex, "point", uv);
  setF(node, "texCoord", tex);
  setF(node, "uDimension", SFInt32{5});
  setF(node, "uOrder", SFInt32{3});
  setF(node, "uClosed", true);
  setF(node, "uTessellation", SFInt32{4});
  setF(node, "vTessellation", SFInt32{1});
  const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
  REQUIRE(mesh.positions.size() == 24);
  REQUIRE(mesh.texcoords.size() == mesh.positions.size());
  CHECK(mesh.positions[0] == SFVec3f{0.5f, 0.5f, 0});
  CHECK(mesh.positions[19] == mesh.positions[0]);
  CHECK(mesh.texcoords[0] == SFVec2f{0.5f, 0});
  CHECK(mesh.texcoords[19] == SFVec2f{2.5f, 0});
}

TEST_CASE(
    "nurbs_patch_multitexture_preserves_channels_and_falls_back_per_net") {
  auto node = patch();
  auto coords = createX3DNode("MultiTextureCoordinate");
  auto shortNet = createX3DNode("TextureCoordinate"),
       valid = createX3DNode("TextureCoordinate");
  setF(shortNet, "point", MFVec2f{{9, 9}});
  setF(valid, "point", MFVec2f{{2, 3}, {4, 3}, {2, 4}, {4, 4}});
  setF(coords, "texCoord", MFNode{shortNet, valid});
  setF(node, "texCoord", coords);
  SUBCASE("trimmed") { setF(node, "trimmingContour", MFNode{outer()}); }
  SUBCASE("untrimmed") {}
  const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
  REQUIRE_FALSE(mesh.positions.empty());
  REQUIRE(mesh.texcoordSets.size() == 2);
  REQUIRE(mesh.texcoordSets[0].size() == mesh.positions.size());
  REQUIRE(mesh.texcoordSets[1].size() == mesh.positions.size());
  CHECK(mesh.texcoords == mesh.texcoordSets[0]);
  for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
    const auto p = mesh.positions[i];
    CHECK(mesh.texcoords[i] == SFVec2f{p.x, p.y});
    CHECK(mesh.texcoordSets[1][i] == SFVec2f{2 + 2 * p.x, 3 + p.y});
  }
}

TEST_CASE("nurbs_trimmed_contour_child_edits_and_input_handlers") {
  auto node = std::dynamic_pointer_cast<NurbsTrimmedSurface>(patch());
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", SFNode{node});
  auto first = polyline({{0, 0}, {1, 0}}),
       second = polyline({{1, 0}, {0, 1}, {0, 0}});
  auto loop = contour({first});
  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  int calls = 0;
  node->setOnAddTrimmingContourHandler([&](const MFNode &value) {
    CHECK(value == MFNode{loop});
    ++calls;
  });
  ctx.postEvent(node.get(), "addTrimmingContour", MFNode{loop});
  ctx.tick(1);
  CHECK(calls == 1);
  const Ray ray{{0.75f, 0.75f, 1}, {0, 0, -1}};
  CHECK(ctx.pick(ray).hit);
  ctx.postEvent(loop.get(), "addChildren", MFNode{second, second});
  ctx.tick(2);
  CHECK(geombounds::getField<MFNode>(*loop, "children", {}) ==
        MFNode{first, second});
  CHECK_FALSE(ctx.pick(ray).hit);
  REQUIRE(ctx.writeField(loop.get(), "removeChildren", MFNode{second}) ==
          FieldWriteResult::Ok);
  CHECK(geombounds::getField<MFNode>(*loop, "children", {}) == MFNode{first});
  CHECK(ctx.pick(ray).hit);

  auto mirror = patch();
  ctx.addRoute({node.get(), "trimmingContour_changed"},
               {mirror.get(), "set_trimmingContour"});
  ctx.postEvent(node.get(), "addTrimmingContour", MFNode{loop});
  ctx.postEvent(node.get(), "removeTrimmingContour", MFNode{outer()});
  ctx.tick(3);
  CHECK(calls == 2);
  CHECK(geombounds::getField<MFNode>(*node, "trimmingContour", {}) ==
        MFNode{loop});
  CHECK(geombounds::getField<MFNode>(*mirror, "trimmingContour", {}).empty());
}

TEST_CASE(
    "nurbs_trimmed_rational_texture_edits_reach_extractor_and_pick_cache") {
  auto node = patch(), texture = createX3DNode("NurbsTextureCoordinate");
  for (auto field : {"uOrder", "vOrder", "uDimension", "vDimension"})
    setF(texture, field, SFInt32{2});
  setF(texture, "controlPoint", MFVec2f(4, {2, 3}));
  setF(node, "texCoord", texture);
  setF(node, "trimmingContour",
       MFNode{contour({polyline({{0, 0}, {0.5, 0}, {0, 1}, {0, 0}})})});
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", node);
  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor extractor(ctx, scene);
  const auto first = extractor.fullSnapshot();
  REQUIRE(first.added.size() == 1);
  CHECK(extractor.sceneWorldBounds().max == SFVec3f{0.5, 1, 0});
  const Ray ray{{0.125f, 0.25f, 1}, {0, 0, -1}};
  const auto hit = ctx.pick(ray);
  REQUIRE(hit.hit);
  CHECK(hit.texCoord == SFVec2f{2, 3});

  ctx.postEvent(texture.get(), "controlPoint", MFVec2f(4, {4, 7}));
  ctx.tick(1);
  REQUIRE(extractor.delta().updatedGeometry == first.added);
  const auto mesh = extractor.item(first.added.front()).mesh;
  REQUIRE_FALSE(mesh->texcoords.empty());
  CHECK(mesh->texcoords.front() == SFVec2f{4, 7});
  const auto changed = ctx.pick(ray);
  REQUIRE(changed.hit);
  CHECK(changed.texCoord == SFVec2f{4, 7});

  ctx.postEvent(texture.get(), "weight", MFDouble{1, -1, 1, 1});
  ctx.tick(2);
  const auto fallback = ctx.pick(ray);
  REQUIRE(fallback.hit);
  CHECK(fallback.texCoord == SFVec2f{0.125f, 0.25f});
}

TEST_CASE("nurbs_trimmed_small_triangles_remain_pickable") {
  auto node = patch();
  constexpr float size = 1e-7f;
  setF(geombounds::getNode(*node, "controlPoint"), "point",
       MFVec3f{{0, 0, 0}, {size, 0, 0}, {0, size, 0}, {size, size, 0}});
  setF(node, "trimmingContour", MFNode{outer()});
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", node);
  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  const auto hit = ctx.pick({{size / 8, size / 2, 1}, {0, 0, -1}});
  REQUIRE(hit.hit);
  CHECK(hit.normal == SFVec3f{0, 0, 1});
  CHECK(hit.texCoord.x == doctest::Approx(0.125));
  CHECK(hit.texCoord.y == doctest::Approx(0.5));
}

TEST_CASE("nurbs_trimmed_samples_every_nonempty_curve_knot_span") {
  auto node = patch(), curve = createX3DNode("NurbsCurve2D");
  setF(curve, "order", SFInt32{2});
  setF(curve, "controlPoint", MFVec2d{{0, 0}, {1, 0}, {0, 1}, {0, 0}});
  // The first span is smaller than even one representable fraction of the
  // range.
  setF(curve, "knot", MFDouble{0, 0, 1e-220, 1e220, 2e220, 2e220});
  setF(node, "trimmingContour", MFNode{contour({curve})});
  CHECK(meshArea(buildLocalMesh(node.get(), geo::builtinProjection())) ==
        doctest::Approx(0.5));
}

TEST_CASE("nurbs_trimmed_normalizes_external_contours_over_large_knot_ranges") {
  const auto node = patch();
  setF(node, "uKnot", MFDouble{-1e308, -1e308, 0, 0});
  setF(node, "trimmingContour",
       MFNode{contour({polyline(
           {{-5e307, 0}, {1e308, 0}, {1e308, 1}, {-5e307, 1}, {-5e307, 0}})})});
  CHECK(meshArea(buildLocalMesh(node.get(), geo::builtinProjection())) ==
        doctest::Approx(0.5));
}

TEST_CASE("nurbs_trimmed_patch_and_curve_accept_opposite_extreme_knots") {
  constexpr double k = 1e308;
  const auto node = patch(), curve = createX3DNode("NurbsCurve2D");
  setF(node, "uKnot", MFDouble{-k, -k, k, k});
  setF(curve, "order", SFInt32{2});
  setF(curve, "knot", MFDouble{-k, -k, -k / 2, 0, k, k});
  setF(curve, "controlPoint", MFVec2d{{-k, 0}, {0, 0}, {-k, 1}, {-k, 0}});
  setF(node, "trimmingContour", MFNode{contour({curve})});
  const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
  CHECK(meshArea(mesh) == doctest::Approx(0.25));
  REQUIRE(mesh.normals.size() == mesh.positions.size());
  for (auto n : mesh.normals)
    CHECK(n == SFVec3f{0, 0, 1});
}
