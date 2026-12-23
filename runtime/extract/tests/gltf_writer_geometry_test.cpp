#include "gltf_writer_test_detail.hpp"

#include "x3d/nodes/Transform.hpp"
#include <limits>

using namespace x3d::test::gltf_writer_detail;

TEST_SUITE_BEGIN("gltf_writer_geometry");

TEST_CASE("glb: DEF/USE placements share one mesh and keep their transforms") {
  const Glb g = exportScene(
      "<Transform DEF='Left' translation='-2 0 0'>"
      "  <Shape DEF='S'><Appearance><Material diffuseColor='1 0 0'/></Appearance>"
      "    <Box/></Shape></Transform>"
      "<Transform DEF='Right' translation='2 0 0'><Shape USE='S'/></Transform>");
  CHECK(g.report.nodes == 2);
  CHECK(g.report.meshes == 1);
  CHECK(g.report.materials == 1);
  CHECK(g.report.triangles == 24); // 12 per box, two placements
  CHECK(count(g.json, "\"mesh\":0") == 2);
  // Column-major matrix: translation in elements 12..14.
  CHECK(has(g.json, "0,0,1,0,-2,0,0,1]"));
  CHECK(has(g.json, "0,0,1,0,2,0,0,1]"));
  CHECK(has(g.json, "\"POSITION\":0"));
  CHECK(has(g.json, "\"NORMAL\":"));
  CHECK(has(g.json, "\"min\":[-1,-1,-1],\"max\":[1,1,1]"));
  CHECK(has(g.json, "\"baseColorFactor\":[1,0,0,1]"));
  CHECK(has(g.json, "\"metallicFactor\":0"));
  CHECK(has(g.json, "\"mode\":4"));
  CHECK(has(g.json, "\"byteLength\":" + std::to_string(g.bin.size()) + "}]"));
}

TEST_CASE("glb: an X3D 4.1 Tangent becomes a unit TANGENT with a sign") {
  const Glb g = exportScene(
      "<Shape><IndexedFaceSet coordIndex='0 1 2 -1'>"
      "  <Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "  <Tangent vector='0.5 0 0 0.5 0 0.25 0 -0.25 0 0 0 1'/>"
      "</IndexedFaceSet></Shape>"
      "<Transform translation='3 0 0'><Shape><IndexedFaceSet coordIndex='0 1 2 -1'>"
      "  <Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet></Shape></Transform>");
  CHECK(count(g.json, "\"TANGENT\":") == 1); // only the mesh that authored one
  const auto json = x3d::json::parse(g.json);
  REQUIRE(json);
  const auto *attrs = json->member("meshes")->at(0).member("primitives")
                          ->at(0).member("attributes");
  REQUIRE(attrs->member("NORMAL"));
  REQUIRE(attrs->member("TANGENT"));
  const auto rows = accessorRows(g, attrs->member("TANGENT")->number);
  REQUIRE(rows.size() == 3);
  CHECK(rows[0] == std::vector<float>{1, 0, 0, 1});
  CHECK(rows[1] == std::vector<float>{0, 1, 0, -1});
  CHECK(rows[2] == std::vector<float>{1, 0, 0, 1}); // degenerate -> +X
}

TEST_CASE("glb: clockwise faces are turned round and solid=FALSE is two-sided") {
  const std::string tri = [](const char *ccw) {
    return std::string("<Shape><IndexedFaceSet solid='false' ccw='") + ccw +
           "' coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>"
           "</IndexedFaceSet></Shape>";
  }("false");
  const Glb g = exportScene(tri);
  CHECK(has(g.json, "\"doubleSided\":true"));
  REQUIRE(g.report.triangles == 1);
  // The index view is the last one written; three uint32 at the buffer's end.
  REQUIRE(g.bin.size() >= 12);
  const std::size_t at = g.bin.size() - 12;
  const std::uint32_t a = u32(g.bin, at), b = u32(g.bin, at + 4),
                      c = u32(g.bin, at + 8);
  // Whatever order the builder emitted, the last two were swapped: the
  // triangle the writer stores has the opposite orientation.
  auto pos = [&](std::uint32_t i, int k) {
    float v;
    std::memcpy(&v, g.bin.data() + i * 12 + static_cast<std::size_t>(k) * 4, 4);
    return v;
  };
  const float ux = pos(b, 0) - pos(a, 0), uy = pos(b, 1) - pos(a, 1);
  const float vx = pos(c, 0) - pos(a, 0), vy = pos(c, 1) - pos(a, 1);
  CHECK(ux * vy - uy * vx < 0); // authored CCW in XY, declared clockwise
}

TEST_CASE("glb: lines are written as unlit LINES with vertex colours") {
  const Glb g = exportScene(
      "<Shape><IndexedLineSet coordIndex='0 1 2 -1' colorPerVertex='true'>"
      "  <Coordinate point='0 0 0 1 0 0 1 1 0'/>"
      "  <Color color='1 0 0 0 1 0 0 0 1'/>"
      "</IndexedLineSet></Shape>");
  CHECK(g.report.nodes == 1);
  CHECK(g.report.triangles == 0);
  CHECK(has(g.json, "\"mode\":1"));
  CHECK(has(g.json, "\"COLOR_0\":"));
  CHECK(has(g.json, "\"baseColorFactor\":[1,1,1,1]"));
  CHECK(has(g.json, "KHR_materials_unlit"));
}

// RigidBody.geometry is an MFNode; the walk used to read it as a shape's SFNode
// geometry, which asserted in debug builds (`x3d extract` on any physics scene).
TEST_CASE("glb: a RigidBody's collidable list is not mistaken for shape geometry") {
  const Glb g = exportScene(
      "<RigidBodyCollection><RigidBody>"
      "  <CollidableShape DEF='C' containerField='geometry'>"
      "    <Shape containerField='shape'><Box/></Shape></CollidableShape>"
      "</RigidBody></RigidBodyCollection>"
      "<CollidableShape USE='C'/>");
  CHECK(g.report.nodes >= 1);
  CHECK(has(g.json, "\"mode\":4"));
}

TEST_CASE("glb: GaussianSplats become KHR_gaussian_splatting point primitives") {
  const Glb g = exportScene(R"(
    <GaussianSplats DEF='S' positions='0 0 0 1 0 0' scales='1 2 3 4 5 6'
      orientations='0 0 0 1 0 0 0 1' opacities='0.5 1'
      sphericalHarmonicsDegree0Coef0='0 0 0 1 1 1'/>
    <Transform translation='0 2 0'><GaussianSplats USE='S'/></Transform>)");
  CHECK(g.report.splats == 1); // one mesh, placed twice
  CHECK(g.report.nodes == 2);
  CHECK(has(g.json, "\"KHR_gaussian_splatting\"]"));
  CHECK(has(g.json, "\"KHR_gaussian_splatting\":{\"kernel\":\"ellipse\","
                    "\"colorSpace\":\"srgb_rec709_display\"}"));
  CHECK(has(g.json, "\"mode\":0"));
  CHECK(count(g.json, "KHR_gaussian_splatting:SH_DEGREE_") == 1); // degree 0 only
  const auto scale = morphAttribute(g, 0, -1, "KHR_gaussian_splatting:SCALE");
  REQUIRE(scale.size() == 2);
  CHECK(scale[1] == std::vector<float>{4, 5, 6});
  const auto rotation = morphAttribute(g, 0, -1, "KHR_gaussian_splatting:ROTATION");
  CHECK(rotation[0] == std::vector<float>{0, 0, 0, 1});
  const auto opacity = morphAttribute(g, 0, -1, "KHR_gaussian_splatting:OPACITY");
  CHECK(opacity[0][0] == doctest::Approx(0.5f));
  const auto color = morphAttribute(g, 0, -1, "COLOR_0");
  // COLOR_0 is linear, so the fallback decodes the splats' sRGB colour.
  CHECK(color[1][0] == doctest::Approx(0.573923f));
  const Glb linear = exportScene(R"(
    <GaussianSplats positions='0 0 0' scales='1 1 1' orientations='0 0 0 1' opacities='1'
      colorSpace='LIN_REC709_DISPLAY' sphericalHarmonicsDegree0Coef0='1 1 1'/>)");
  CHECK(morphAttribute(linear, 0, -1, "COLOR_0")[0][0] == doctest::Approx(0.5f + 0.2820948f));
}

TEST_CASE("glb: a non-finite transform is written as a decomposable identity matrix") {
  sdk::X3DDocument doc = sdk::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Transform DEF='T' translation='1 0 0'>"
      "<Shape><Box/></Shape></Transform></Scene></X3D>",
      sdk::Encoding::XML);
  auto t = std::dynamic_pointer_cast<x3d::nodes::Transform>(doc.scene.defs.at("T"));
  REQUIRE(t);
  const float nan = std::numeric_limits<float>::quiet_NaN();
  t->setScale({nan, 1.0f, 1.0f});
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  sdk::SceneExtractor ex(ctx, doc.scene);
  const std::string glb = sdk::writeGlb(ex, ex.fullSnapshot().added);
  const std::string json = glb.substr(20, u32(glb, 12));
  const auto parsed = x3d::json::parse(json);
  REQUIRE(parsed);
  for (const auto &node : parsed->member("nodes")->array()) {
    const auto *matrix = node.member("matrix");
    if (!matrix) continue;
    REQUIRE(matrix->array().size() == 16);
    CHECK(matrix->array()[3].number == 0);
    CHECK(matrix->array()[7].number == 0);
    CHECK(matrix->array()[11].number == 0);
    CHECK(matrix->array()[15].number == 1);
    // No all-zero 3x3 block.
    CHECK((matrix->array()[0].number != 0 || matrix->array()[1].number != 0 ||
           matrix->array()[2].number != 0));
  }
}

TEST_CASE("glb: vertex colours are clamped to 0..1") {
  const Glb g = exportScene(
      "<Shape><IndexedTriangleSet index='0 1 2'><Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "<Color color='2 0 0 0 -1 0 0 0 1'/></IndexedTriangleSet></Shape>");
  const auto color = morphAttribute(g, 0, -1, "COLOR_0");
  CHECK(color[0][0] == 1.0f);
  CHECK(color[1][1] == 0.0f);
}

TEST_CASE("glb: a placement with shear is two nodes that compose to it") {
  // A rotation below a non-uniform scale: no glTF matrix may hold it.
  for (const std::string scale : {"1 3 1", "-2 0.5 1", "2 1 0.001"}) {
    CAPTURE(scale);
    const Glb g = exportScene("<Transform translation='1 2 3' scale='" + scale +
                              "'><Transform rotation='0 0.6 0.8 0.7'><Shape><Box/></Shape>"
                              "</Transform></Transform>");
    CHECK(!has(g.json, "\"matrix\""));
    const auto json = x3d::json::parse(g.json);
    REQUIRE(json);
    const auto &nodes = member(*json, "nodes");
    const auto numbers = [](const x3d::json::Value &v) {
      std::vector<float> out;
      for (const auto &n : v.array()) out.push_back(float(n.number));
      return out;
    };
    // glTF: T * R * S, R from the unit quaternion.
    const auto local = [&](const x3d::json::Value &node) {
      sdk::Mat4 m = sdk::Mat4::identity();
      if (const auto *t = node.member("translation")) {
        const auto v = numbers(*t);
        m = sdk::Mat4::translation({v[0], v[1], v[2]});
      }
      const auto q = numbers(member(node, "rotation"));
      const float s = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
      CHECK(s * s + q[3] * q[3] == doctest::Approx(1.0f));
      if (s > 0) m = m * sdk::Mat4::rotation({q[0] / s, q[1] / s, q[2] / s, 2 * std::atan2(s, q[3])});
      if (const auto *k = node.member("scale")) {
        const auto v = numbers(*k);
        m = m * sdk::Mat4::scale({v[0], v[1], v[2]});
      }
      return m;
    };
    const auto &outer = nodes.at(std::size_t(member(member(*json, "scenes").at(0), "nodes").at(0).number));
    const auto &inner = nodes.at(std::size_t(member(outer, "children").at(0).number));
    REQUIRE(inner.member("mesh"));
    const sdk::Mat4 written = local(outer) * local(inner);
    std::istringstream in(scale);
    x3d::core::SFVec3f k{};
    in >> k.x >> k.y >> k.z;
    const sdk::Mat4 expected = sdk::Mat4::translation({1, 2, 3}) * sdk::Mat4::scale(k) *
                               sdk::Mat4::rotation({0, 0.6f, 0.8f, 0.7f});
    for (std::size_t i = 0; i < 16; ++i)
      CHECK(written.m[i] == doctest::Approx(expected.m[i]).epsilon(1e-5));
  }
  // A rotated non-uniform scale without shear stays one matrix.
  const Glb plain = exportScene("<Transform rotation='0 0 1 0.7' scale='1 3 1'><Shape><Box/></Shape></Transform>");
  CHECK(has(plain.json, "\"matrix\""));
}

TEST_SUITE_END();
