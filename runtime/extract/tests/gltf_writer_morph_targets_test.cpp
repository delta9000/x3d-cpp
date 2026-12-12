#include "gltf_writer_test_detail.hpp"

using namespace x3d::test::gltf_writer_detail;

namespace {

std::size_t morphTargetCount(const Glb &g, std::size_t mesh) {
  const auto json = x3d::json::parse(g.json);
  const auto *primitive =
      &json->member("meshes")->at(mesh).member("primitives")->at(0);
  const auto *targets = primitive->member("targets");
  return targets ? targets->array().size() : 0;
}

} // namespace

TEST_SUITE_BEGIN("gltf_writer_morph_targets");

TEST_CASE("glb: coordinate and texture-coordinate animation become morph targets") {
  const Glb g = exportScene(
      "<TimeSensor DEF='Clock' cycleInterval='2'/>"
      "<Shape DEF='Flag'><Appearance><Material/><PixelTexture image='1 1 3 0xFF0000'/>"
      "</Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 -1' texCoordIndex='0 1 2 -1'>"
      "<Coordinate DEF='Pts' point='0 0 0 1 0 0 0 1 0'/>"
      "<TextureCoordinate DEF='TC' point='0 0 1 0 0 1'/>"
      "</IndexedFaceSet></Shape>"
      "<Transform translation='3 0 0'><Shape USE='Flag'/></Transform>"
      // A jump at 0.5 gives two targets there.
      "<CoordinateInterpolator DEF='CI' key='0 0.5 0.5 1' keyValue='"
      "  0 0 0 1 0 0 0 1 0  0 0 0 1 0 1 0 1 0  0 0 0 1 0 0 0 1 0  0 0 0 2 0 0 0 1 0'/>"
      "<CoordinateInterpolator2D DEF='TI' key='0 1' keyValue='0 0 1 0 0 1  1 0 2 0 1 1'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='CI' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='TI' toField='set_fraction'/>"
      "<ROUTE fromNode='CI' fromField='value_changed' toNode='Pts' toField='point'/>"
      "<ROUTE fromNode='TI' fromField='value_changed' toNode='TC' toField='point'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.animations == 1);
  // Keys 0, 0.5 (twice) and 1: four targets, each with position, normal and
  // texture-coordinate differences; the mesh starts at weight 0.
  CHECK(count(g.json, "{\"POSITION\":") == 5);
  CHECK(has(g.json, "\"weights\":[0,0,0,0]}"));
  CHECK(count(g.json, "\"TEXCOORD_0\":") == 5);
  // Both placements of the shared geometry get the weights channel.
  CHECK(count(g.json, "\"path\":\"weights\"") == 2);
  // One-hot weights: 4 keys x 4 targets.
  CHECK(has(g.json, "\"count\":16,\"type\":\"SCALAR\"}"));
  CHECK(has(g.json, "\"count\":4,\"type\":\"SCALAR\",\"min\":[0],\"max\":[2]"));
}

TEST_CASE("glb: a CoordinateInterpolator2D on its own becomes texture-coordinate morph targets") {
  const Glb g = exportScene(
      "<TimeSensor DEF='Clock' cycleInterval='2'/>"
      "<Shape><Appearance><Material/><PixelTexture image='1 1 3 0xFF0000'/></Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 -1' texCoordIndex='0 1 2 -1'>"
      "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "<TextureCoordinate DEF='TC' point='0 0 1 0 0 1'/>"
      "</IndexedFaceSet></Shape>"
      "<CoordinateInterpolator2D DEF='TI' key='0 1' keyValue='0 0 1 0 0 1  0 0 2 0 0 3'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='TI' toField='set_fraction'/>"
      "<ROUTE fromNode='TI' fromField='value_changed' toNode='TC' toField='point'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.animations == 1);
  REQUIRE(morphTargetCount(g, 0) == 2);
  // At key 1 the second corner's s grows by 1 and the third's t by 2 (t is
  // flipped in glTF, so its difference is -2).
  const auto last = morphAttribute(g, 0, 1, "TEXCOORD_0");
  REQUIRE(last.size() == 3);
  CHECK(last[1][0] == doctest::Approx(1.0f));
  CHECK(last[2][1] == doctest::Approx(-2.0f));
  const auto first = morphAttribute(g, 0, 0, "TEXCOORD_0");
  for (const auto &row : first) CHECK(row[0] == 0.0f);
}

TEST_CASE("glb: morph targets keep the shape's TextureTransform") {
  // The mesh has the TextureTransform baked into its texture coordinates; a
  // coordinate animation must not undo it.
  const Glb g = exportScene(
      "<TimeSensor DEF='Clock' cycleInterval='2'/>"
      "<Shape><Appearance><Material/><PixelTexture image='1 1 3 0xFF0000'/>"
      "<TextureTransform scale='4 4'/></Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 -1' texCoordIndex='0 1 2 -1'>"
      "<Coordinate DEF='Pts' point='0 0 0 1 0 0 0 1 0'/>"
      "<TextureCoordinate point='0 0 1 0 0 1'/>"
      "</IndexedFaceSet></Shape>"
      "<CoordinateInterpolator DEF='CI' key='0 1' keyValue='0 0 0 1 0 0 0 1 0  0 0 0 2 0 0 0 2 0'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='CI' toField='set_fraction'/>"
      "<ROUTE fromNode='CI' fromField='value_changed' toNode='Pts' toField='point'/>");
  const auto base = morphAttribute(g, 0, -1, "TEXCOORD_0");
  REQUIRE(base.size() == 3);
  CHECK(base[1][0] == doctest::Approx(4.0f)); // scaled by the TextureTransform
  REQUIRE(morphTargetCount(g, 0) == 2);
  for (int k = 0; k < 2; ++k)
    for (const auto &row : morphAttribute(g, 0, k, "TEXCOORD_0")) {
      CHECK(row[0] == doctest::Approx(0.0f));
      CHECK(row[1] == doctest::Approx(0.0f));
    }
  CHECK(morphAttribute(g, 0, 1, "POSITION")[1][0] == doctest::Approx(1.0f));
}

TEST_CASE("glb: an animated TextureTransform becomes texture-coordinate morph targets") {
  const Glb g = exportScene(
      "<TimeSensor DEF='Clock' cycleInterval='2'/>"
      "<Shape><Appearance><Material/><PixelTexture image='1 1 3 0xFF0000'/>"
      "<TextureTransform DEF='TT'/></Appearance>"
      "<IndexedFaceSet DEF='G' coordIndex='0 1 2 -1' texCoordIndex='0 1 2 -1'>"
      "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "<TextureCoordinate point='0 0 1 0 0 1'/>"
      "</IndexedFaceSet></Shape>"
      // The same geometry with no TextureTransform: its own, static mesh.
      "<Transform translation='3 0 0'><Shape><Appearance><Material/></Appearance>"
      "<IndexedFaceSet USE='G'/></Shape></Transform>"
      // A TextureTransform on no shape: counted.
      "<Shape><Appearance><TextureTransform DEF='Unused'/></Appearance></Shape>"
      "<PositionInterpolator2D DEF='Slide' key='0 1' keyValue='0 0 1 0'/>"
      "<ScalarInterpolator DEF='Turn' key='0 1' keyValue='0 3.14159265'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Slide' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Turn' toField='set_fraction'/>"
      "<ROUTE fromNode='Slide' fromField='value_changed' toNode='TT' toField='set_translation'/>"
      "<ROUTE fromNode='Turn' fromField='value_changed' toNode='TT' toField='set_rotation'/>"
      "<ROUTE fromNode='Slide' fromField='value_changed' toNode='Unused' toField='set_center'/>");
  CHECK(g.report.skippedAnimationRoutes == 1); // Unused
  CHECK(g.report.animations == 1);
  // The textured placement and the plain one do not share a glTF mesh.
  CHECK(g.report.meshes == 2);
  // The rotation is not linear in texture space: 8 samples per key interval.
  REQUIRE(morphTargetCount(g, 0) == 9);
  // At key 1 the corner at (0,0) moves to (1,0) and turns half a turn about
  // the origin to (-1,0).
  const auto last = morphAttribute(g, 0, 8, "TEXCOORD_0");
  CHECK(last[0][0] == doctest::Approx(-1.0f).epsilon(1e-4));
  CHECK(last[0][1] == doctest::Approx(0.0f).epsilon(1e-4));
  for (const auto &row : morphAttribute(g, 0, 0, "TEXCOORD_0")) CHECK(row[0] == 0.0f);
}

TEST_CASE("glb: a geometry's own MF field can be morphed, and bad morphs are counted") {
  const Glb g = exportScene(
      "<Shape><Extrusion DEF='Tube' spine='0 0 0 0 1 0'/></Shape>"
      "<Shape><IndexedFaceSet coordIndex='0 1 2 -1'>"
      "  <Coordinate DEF='Short' point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape>"
      "<Shape><IndexedFaceSet coordIndex='0 1 2 -1'>"
      "  <Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "  <Normal DEF='N' vector='0 0 1 0 0 1 0 0 1'/></IndexedFaceSet></Shape>"
      "<Coordinate DEF='Loose' point='0 0 0'/>"
      "<CoordinateInterpolator DEF='S' key='0 1' keyValue='0 0 0 0 1 0  0 0 0 1 2 0'/>"
      "<CoordinateInterpolator DEF='Bad' key='0 1' keyValue='0 0 0 1 0 0 0 1 0  1 1 1'/>"
      "<NormalInterpolator DEF='NI' key='0 1' keyValue='0 0 1 0 0 1 0 0 1  1 0 0 1 0 0 1 0 0'/>"
      "<ROUTE fromNode='S' fromField='value_changed' toNode='Tube' toField='set_spine'/>"
      "<ROUTE fromNode='Bad' fromField='value_changed' toNode='Short' toField='point'/>"
      "<ROUTE fromNode='NI' fromField='value_changed' toNode='N' toField='vector'/>"
      // Not inside any shape's geometry.
      "<ROUTE fromNode='S' fromField='value_changed' toNode='Loose' toField='point'/>");
  CHECK(g.report.animations == 1);
  CHECK(count(g.json, "\"path\":\"weights\"") == 2); // Tube and the normals
  CHECK(g.report.skippedAnimationRoutes == 2);       // Bad, Loose
}

TEST_SUITE_END();
