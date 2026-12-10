// GltfWriter: the GLB container, instancing, the material mapping and the
// conversions glTF needs (winding, texture-coordinate origin).
#include "x3d/sdk.hpp"
#include "x3d/nodes/Transform.hpp"
#include "JsonLite.hpp"

#include "doctest/doctest.h"
#include <algorithm>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;

namespace {

struct Glb {
  std::string json;
  std::string bin;
  sdk::GltfWriteReport report;
};

std::uint32_t u32(const std::string &s, std::size_t at) {
  std::uint32_t v = 0;
  std::memcpy(&v, s.data() + at, 4);
  return v;
}

Glb exportScene(const std::string &body, const sdk::GltfWriteOptions &options = {}) {
  const std::string text =
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>";
  sdk::X3DDocument doc = sdk::parseDocument(text, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  sdk::SceneExtractor ex(ctx, doc.scene);
  const auto frame = ex.fullSnapshot();
  Glb out;
  const std::string glb = sdk::writeGlb(ex, frame.added, options, &out.report);

  REQUIRE(glb.size() >= 20);
  CHECK(glb.compare(0, 4, "glTF") == 0);
  CHECK(u32(glb, 4) == 2);
  CHECK(u32(glb, 8) == glb.size());
  CHECK(glb.size() % 4 == 0);
  const std::uint32_t jsonLen = u32(glb, 12);
  CHECK(glb.compare(16, 4, "JSON") == 0);
  CHECK(jsonLen % 4 == 0);
  out.json = glb.substr(20, jsonLen);
  if (glb.size() > 20 + jsonLen) {
    const std::uint32_t binLen = u32(glb, 20 + jsonLen);
    CHECK(glb.compare(24 + jsonLen, 4, std::string("BIN\0", 4)) == 0);
    CHECK(binLen % 4 == 0);
    out.bin = glb.substr(28 + jsonLen, binLen);
    CHECK(28 + jsonLen + binLen == glb.size());
  }
  return out;
}

bool has(const std::string &text, const std::string &needle) {
  return text.find(needle) != std::string::npos;
}

std::size_t count(const std::string &text, const std::string &needle) {
  std::size_t n = 0;
  for (std::size_t at = text.find(needle); at != std::string::npos;
       at = text.find(needle, at + needle.size()))
    ++n;
  return n;
}

const x3d::json::Value &member(const x3d::json::Value &value, const char *name) {
  const auto *result = value.member(name);
  REQUIRE_MESSAGE(result, "Missing JSON member ", name);
  return *result;
}

// The float rows of accessor `index`, read from the BIN chunk.
std::vector<std::vector<float>> accessorRows(const Glb &g, double index) {
  const auto json = x3d::json::parse(g.json);
  REQUIRE(json);
  const auto *accessor = &json->member("accessors")->at(std::size_t(index));
  const std::string type(accessor->member("type")->str());
  const std::size_t width = type == "SCALAR" ? 1 : std::size_t(type.back() - '0');
  const auto *view = &json->member("bufferViews")
                          ->at(std::size_t(accessor->member("bufferView")->number));
  std::size_t at = 0;
  if (const auto *o = view->member("byteOffset")) at += std::size_t(o->number);
  if (const auto *o = accessor->member("byteOffset")) at += std::size_t(o->number);
  std::vector<std::vector<float>> rows(std::size_t(accessor->member("count")->number));
  for (auto &row : rows) {
    row.resize(width);
    std::memcpy(row.data(), g.bin.data() + at, width * 4);
    at += width * 4;
  }
  return rows;
}

// Attribute `name` of morph target `target` of mesh `mesh`'s first primitive
// (target -1: the primitive's own attribute).
std::vector<std::vector<float>> morphAttribute(const Glb &g, std::size_t mesh,
                                               int target, const std::string &name) {
  const auto json = x3d::json::parse(g.json);
  REQUIRE(json);
  const auto *primitive =
      &json->member("meshes")->at(mesh).member("primitives")->at(0);
  const x3d::json::Value *attributes =
      target < 0 ? primitive->member("attributes")
                 : &primitive->member("targets")->at(std::size_t(target));
  const auto *index = attributes->member(name);
  REQUIRE(index);
  return accessorRows(g, index->number);
}

std::size_t morphTargetCount(const Glb &g, std::size_t mesh) {
  const auto json = x3d::json::parse(g.json);
  const auto *primitive =
      &json->member("meshes")->at(mesh).member("primitives")->at(0);
  const auto *targets = primitive->member("targets");
  return targets ? targets->array().size() : 0;
}

} // namespace

TEST_CASE("glb: an empty scene is a valid, bufferless asset") {
  const Glb g = exportScene("");
  CHECK(has(g.json, "\"asset\":{\"version\":\"2.0\""));
  CHECK(has(g.json, "\"scenes\":[{}]"));
  CHECK(!has(g.json, "\"buffers\""));
  CHECK(g.bin.empty());
  CHECK(g.report.nodes == 0);
}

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

TEST_CASE("glb: material models map to PBR, unlit and alpha") {
  const Glb g = exportScene(
      "<Shape><Appearance><PhysicalMaterial baseColor='0.2 0.4 0.6' "
      "  metallic='0.25' roughness='0.5' emissiveColor='0 0 1'/></Appearance>"
      "  <Sphere/></Shape>"
      "<Shape><Appearance><Material transparency='0.5'/></Appearance>"
      "  <Sphere/></Shape>"
      "<Shape><Appearance><UnlitMaterial emissiveColor='0 1 0'/></Appearance>"
      "  <Sphere/></Shape>");
  CHECK(g.report.materials == 3);
  CHECK(has(g.json, "\"baseColorFactor\":[0.200000003,0.400000006,0.600000024,1]"));
  CHECK(has(g.json, "\"metallicFactor\":0.25,\"roughnessFactor\":0.5"));
  CHECK(has(g.json, "\"emissiveFactor\":[0,0,1]"));
  CHECK(has(g.json, "0.5],\"metallicFactor\":0"));
  CHECK(has(g.json, "\"alphaMode\":\"BLEND\""));
  CHECK(has(g.json, "\"baseColorFactor\":[0,1,0,1]"));
  CHECK(has(g.json, "\"extensions\":{\"KHR_materials_unlit\":{}}"));
  CHECK(has(g.json, "\"extensionsUsed\":[\"KHR_materials_unlit\"]"));
}

TEST_CASE("glb: alphaMode follows the Appearance, and AUTO blends what carries alpha") {
  const char *tri = "<IndexedFaceSet coordIndex='0 1 2 -1'>"
                    "<Coordinate point='0 0 0 1 0 0 0 1 0'/></IndexedFaceSet>";
  auto shape = [&](const char *appearance, const char *geometry) {
    return exportScene((std::string("<Shape><Appearance ") + appearance +
                        "><Material transparency='0.5'/></Appearance>" + geometry + "</Shape>")
                           .c_str());
  };
  // 12.4.2: OPAQUE ignores the alpha it still writes; MASK cuts out at alphaCutoff.
  const Glb opaque = shape("alphaMode='OPAQUE'", tri);
  CHECK(has(opaque.json, "0.5],\"metallicFactor\":0"));
  CHECK(!has(opaque.json, "\"alphaMode\""));
  const Glb mask = shape("alphaMode='MASK' alphaCutoff='0.25'", tri);
  CHECK(has(mask.json, "\"alphaMode\":\"MASK\",\"alphaCutoff\":0.25"));
  const Glb blend = shape("alphaMode='BLEND'", tri);
  CHECK(has(blend.json, "\"alphaMode\":\"BLEND\""));
  const Glb automatic = shape("", tri);
  CHECK(has(automatic.json, "\"alphaMode\":\"BLEND\""));

  // 17.2.2.3: a ColorRGBA node replaces the alpha (COLOR_0 multiplies the
  // factor, so the factor's alpha goes to 1); a Color node keeps the material's.
  const Glb rgba = shape("", "<IndexedFaceSet coordIndex='0 1 2 -1'>"
                             "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
                             "<ColorRGBA color='1 0 0 0.25 0 1 0 0.25 0 0 1 0.25'/></IndexedFaceSet>");
  CHECK(has(rgba.json, "\"baseColorFactor\":[1,1,1,1]"));
  CHECK(has(rgba.json, "\"alphaMode\":\"BLEND\""));
  const Glb rgb = shape("", "<IndexedFaceSet coordIndex='0 1 2 -1'>"
                            "<Coordinate point='0 0 0 1 0 0 0 1 0'/>"
                            "<Color color='1 0 0 0 1 0 0 0 1'/></IndexedFaceSet>");
  CHECK(has(rgb.json, "\"baseColorFactor\":[1,1,1,0.5]"));
  CHECK(has(rgb.json, "\"alphaMode\":\"BLEND\""));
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

TEST_CASE("glb: url textures are referenced and t is flipped") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material/>"
      "  <ImageTexture url='\"wood.tga\" \"wood.PNG\"' repeatS='false'/>"
      "</Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 -1' texCoordIndex='0 1 2 -1'>"
      "  <Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "  <TextureCoordinate point='0 0 1 0 0 1'/>"
      "</IndexedFaceSet></Shape>"
      "<Shape><Appearance><Material/><PixelTexture image='1 1 1 255'/>"
      "</Appearance><Box/></Shape>");
  CHECK(g.report.textures == 2);
  CHECK(g.report.droppedTextures == 0);
  CHECK(g.report.embeddedImages == 1); // the PixelTexture
  CHECK(has(g.json, "\"images\":[{\"uri\":\"wood.PNG\"},{\"bufferView\":"));
  CHECK(has(g.json, "\"mimeType\":\"image/png\""));
  CHECK(has(g.json, "\"samplers\":[{\"wrapS\":33071,\"wrapT\":10497}"));
  CHECK(has(g.json, "\"baseColorTexture\":{\"index\":0}"));
  CHECK(has(g.json, "\"TEXCOORD_0\":"));
  // The first mesh's views are position, normal, texcoord: 3 vertices each.
  // t = 0,0,1 authored becomes 1,1,0.
  const std::size_t uv = 3 * 12 * 2;
  auto f = [&](std::size_t i) {
    float v;
    std::memcpy(&v, g.bin.data() + uv + i * 4, 4);
    return v;
  };
  float tsum = f(1) + f(3) + f(5);
  CHECK(tsum == doctest::Approx(2.0f));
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

TEST_CASE("glb: a PixelTexture is embedded as a PNG, top row first") {
  // 1x2 RGB: X3D lists the bottom row first, so red is the bottom pixel.
  const Glb g = exportScene(
      "<Shape><Appearance><Material/>"
      "<PixelTexture image='1 2 3 0xFF0000 0x0000FF'/></Appearance><Box/></Shape>");
  REQUIRE(g.report.embeddedImages == 1);
  const std::size_t at = g.bin.find(std::string("\x89PNG\r\n\x1a\n", 8));
  REQUIRE(at != std::string::npos);
  CHECK(at % 4 == 0);
  // IHDR: width 1, height 2, depth 8, colour type 2 (RGB).
  const unsigned char *ihdr =
      reinterpret_cast<const unsigned char *>(g.bin.data()) + at + 16;
  CHECK(ihdr[3] == 1);
  CHECK(ihdr[7] == 2);
  CHECK(ihdr[8] == 8);
  CHECK(ihdr[9] == 2);
  // IDAT payload: zlib header (2), stored-block header (5), then two rows of
  // filter byte + RGB. The first row is the image's top: blue.
  const std::size_t idat = g.bin.find("IDAT", at);
  REQUIRE(idat != std::string::npos);
  const unsigned char *rows =
      reinterpret_cast<const unsigned char *>(g.bin.data()) + idat + 4 + 7;
  CHECK(rows[0] == 0);
  CHECK(rows[1] == 0x00);
  CHECK(rows[3] == 0xFF); // blue on top
  CHECK(rows[5] == 0xFF); // red below
  CHECK(rows[7] == 0x00);
  // One image shared by a second shape using an equal PixelTexture.
  const Glb two = exportScene(
      "<Shape><Appearance><Material/><PixelTexture image='1 1 1 255'/>"
      "</Appearance><Box/></Shape>"
      "<Shape><Appearance><Material/><PixelTexture image='1 1 1 255'/>"
      "</Appearance><Sphere/></Shape>");
  CHECK(two.report.embeddedImages == 1);
}

TEST_CASE("glb: lights become KHR_lights_punctual nodes aimed in world space") {
  const Glb g = exportScene(
      "<DirectionalLight direction='1 0 0' color='1 0.5 0' intensity='0.5' global='true'/>"
      "<Transform translation='0 3 0'>"
      "  <PointLight location='1 0 0' radius='7'/>"
      "  <SpotLight direction='0 -1 0' beamWidth='2' cutOffAngle='0.5'/>"
      "</Transform><Shape><Box/></Shape>");
  CHECK(g.report.lights == 3);
  CHECK(g.report.nodes == 1); // items only
  CHECK(has(g.json, "\"extensionsUsed\":[\"KHR_materials_unlit\",\"KHR_lights_punctual\"]"));
  CHECK(has(g.json, "{\"type\":\"directional\",\"color\":[1,0.5,0],\"intensity\":0.5}"));
  CHECK(has(g.json, "{\"type\":\"point\",\"color\":[1,1,1],\"intensity\":1,\"range\":7}"));
  // beamWidth > cutOffAngle: inner is pulled just inside outer.
  CHECK(has(g.json, "\"outerConeAngle\":0.5}"));
  CHECK(has(g.json, "\"innerConeAngle\":0.49999"));
  // -Z turned to +X is a quarter turn about -Y: (0, -sin45, 0, cos45).
  CHECK(has(g.json, "\"rotation\":[0,-0.707106781,0,0.707106781]"));
  CHECK(has(g.json, "\"translation\":[1,3,0]"));
  // -Z turned to -Y is a quarter turn about -X.
  CHECK(has(g.json, "\"translation\":[0,3,0],\"rotation\":[-0.707106781,0,0,0.707106781]"));
}

TEST_CASE("glb: viewpoints become cameras, the bound one first") {
  const Glb g = exportScene(
      "<Transform translation='0 0 5'>"
      "  <Viewpoint DEF='Side' description='side view' position='1 2 3' "
      "    fieldOfView='0.5' nearDistance='0.25' farDistance='80'/></Transform>"
      "<OrthoViewpoint DEF='Top' fieldOfView='-2 -1 2 1' position='0 9 0'/>"
      "<GeoViewpoint/><Shape><Box/></Shape>");
  CHECK(g.report.cameras == 3);
  CHECK(g.report.skippedViewpoints == 0);
  CHECK(has(g.json,
            "\"cameras\":[{\"type\":\"perspective\",\"perspective\":"
            "{\"yfov\":0.5,\"znear\":0.25,\"zfar\":80},\"name\":\"side view\"}"));
  CHECK(has(g.json, "{\"type\":\"orthographic\",\"orthographic\":"
                    "{\"xmag\":2,\"ymag\":1,\"znear\":0,\"zfar\":10000},"
                    "\"name\":\"Top\"}"));
  CHECK(has(g.json, "{\"camera\":0,\"name\":\"side view\","
                    "\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,1,2,8,1]}"));
  CHECK(has(g.json, "0,9,0,1]}"));
}

TEST_CASE("glb: GeoViewpoint uses its GeoOrigin and geographic tangent frame") {
  const Glb g = exportScene(
      "<Transform translation='1 2 3'>"
      "  <GeoViewpoint DEF='Survey' geoSystem='&quot;GD&quot; &quot;WE&quot; &quot;longitude_first&quot;'"
      "    position='2 1 50' orientation='0 0 1 1.5707963268' fieldOfView='0.625'>"
      "    <GeoOrigin geoSystem='&quot;GC&quot;' geoCoords='6378147 0 0' rotateYUp='true'/>"
      "  </GeoViewpoint>"
      "</Transform>"
      "<Viewpoint DEF='Other'/>");
  REQUIRE(g.report.cameras == 2);
  const auto json = x3d::json::parseComplete(g.json);
  const auto &camera = member(*json, "cameras").at(0);
  CHECK(member(camera, "name").str() == "Survey");
  CHECK(member(member(camera, "perspective"), "yfov").number == 0.625);
  const auto &node = member(*json, "nodes").at(0);
  CHECK(member(node, "camera").number == 0);
  const auto &m = member(node, "matrix").array();
  REQUIRE(m.size() == 16);

  // WGS84 geodetic to ECEF, then map the equatorial origin's east/up/south
  // axes to +Y/+X/-Z in ECEF. The origin is 10 m above the ellipsoid.
  constexpr double a = 6378137.0;
  constexpr double f = 1.0 / 298.257223563;
  constexpr double e2 = f * (2.0 - f);
  const double lat = std::acos(-1.0) / 180.0, lon = 2 * lat;
  const double n = a / std::sqrt(1.0 - e2 * std::sin(lat) * std::sin(lat));
  CHECK(m[12].number == doctest::Approx(1 + (n + 50) * std::cos(lat) * std::sin(lon)).epsilon(1e-7));
  CHECK(m[13].number == doctest::Approx(2 + (n + 50) * std::cos(lat) * std::cos(lon) - (a + 10)).epsilon(1e-7));
  CHECK(m[14].number == doctest::Approx(3 - (n * (1.0 - e2) + 50) * std::sin(lat)).epsilon(1e-7));
  // A quarter-turn about the camera's tangent +Z sends its +X to geodetic up.
  CHECK(m[0].number == doctest::Approx(std::cos(lat) * std::sin(lon)).epsilon(1e-6));
  CHECK(m[1].number == doctest::Approx(std::cos(lat) * std::cos(lon)).epsilon(1e-6));
  CHECK(m[2].number == doctest::Approx(-std::sin(lat)).epsilon(1e-6));
}

TEST_CASE("glb: GeoViewpoint orientation and field of view animate") {
  const Glb g = exportScene(
      "<GeoViewpoint DEF='Survey' position='0 0 50' orientation='0 1 0 0.5'>"
      "  <GeoOrigin geoCoords='0 0 10' rotateYUp='true'/>"
      "</GeoViewpoint>"
      "<TimeSensor DEF='Clock' cycleInterval='2'/>"
      "<OrientationInterpolator DEF='Turn' key='0 1' keyValue='0 1 0 0.5, 0 1 0 1.5'/>"
      "<ScalarInterpolator DEF='Zoom' key='0 1' keyValue='0.00005 3.14158'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Turn' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Zoom' toField='set_fraction'/>"
      "<ROUTE fromNode='Turn' fromField='value_changed' toNode='Survey' toField='orientation'/>"
      "<ROUTE fromNode='Zoom' fromField='value_changed' toNode='Survey' toField='fieldOfView'/>");
  CHECK(g.report.animationChannels == 2);
  CHECK(g.report.pointerChannels == 1);
  CHECK(g.report.skippedAnimationRoutes == 0);
  const auto json = x3d::json::parseComplete(g.json);
  const auto &nodes = member(*json, "nodes").array();
  const auto &frame = nodes.at(0);
  CHECK(member(frame, "matrix").at(13).number == 40);
  const auto child = static_cast<std::size_t>(member(frame, "children").at(0).number);
  const auto &camera = nodes.at(child);
  CHECK(member(camera, "camera").number == 0);
  CHECK(member(camera, "rotation").at(1).number == doctest::Approx(std::sin(0.25)));
  CHECK(!camera.member("translation"));
  const auto &anim = member(*json, "animations").at(0);
  const auto &samplers = member(anim, "samplers").array();
  const auto &channels = member(anim, "channels").array();
  REQUIRE(channels.size() == 2);
  bool sawRotation = false, sawFov = false;
  for (const auto &ch : channels) {
    const auto &target = member(ch, "target");
    const auto &sampler = samplers.at(static_cast<std::size_t>(member(ch, "sampler").number));
    const auto values = accessorRows(g, member(sampler, "output").number);
    REQUIRE(values.size() == 2);
    if (member(target, "path").str() == "rotation") {
      sawRotation = true;
      CHECK(member(target, "node").number == child);
      CHECK(values.back().at(1) == doctest::Approx(std::sin(0.75)));
    } else {
      sawFov = true;
      const auto &pointer = member(member(target, "extensions"), "KHR_animation_pointer");
      CHECK(member(pointer, "pointer").str() == "/cameras/0/perspective/yfov");
      CHECK(values.front().at(0) == 0.00005f);
      CHECK(values.back().at(0) == 3.14158f);
    }
  }
  CHECK(sawRotation);
  CHECK(sawFov);
}

TEST_CASE("glb: geographic position animation is reported and retains the static camera") {
  const Glb g = exportScene(
      "<GeoViewpoint DEF='Survey' position='0 0 50'>"
      "<GeoOrigin geoCoords='0 0 10' rotateYUp='true'/></GeoViewpoint>"
      "<TimeSensor DEF='Clock'/><GeoPositionInterpolator DEF='Fly' key='0 1' "
      "keyValue='0 0 50, 1 0 50'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Fly' toField='set_fraction'/>"
      "<ROUTE fromNode='Fly' fromField='geovalue_changed' toNode='Survey' toField='set_position'/>");
  CHECK(g.report.skippedAnimationRoutes == 1);
  CHECK(g.report.animationChannels == 0);
  const auto json = x3d::json::parseComplete(g.json);
  const auto &camera = member(*json, "nodes").at(0);
  CHECK(member(camera, "matrix").at(13).number == 40);
}

TEST_CASE("glb: non-finite perspective fields produce a usable projection") {
  sdk::GltfSceneExtras extras;
  auto &camera = extras.cameras.emplace_back();
  camera.znear = camera.zfar = std::numeric_limits<float>::infinity();
  camera.yfov = std::numeric_limits<float>::quiet_NaN();
  const auto bytes = sdk::writeGlb({}, extras);
  const auto json = x3d::json::parseComplete(bytes.substr(20, u32(bytes, 12)));
  const auto &projection = member(member(*json, "cameras").at(0), "perspective");
  CHECK(member(projection, "yfov").number == doctest::Approx(std::acos(-1) / 4));
  CHECK(member(projection, "znear").number == 0.1);
  CHECK_FALSE(projection.member("zfar"));
}

TEST_CASE("glb: bound Background writes gradients, the clear colour and six images") {
  const Glb g = exportScene(
      "<Background skyColor='1 0 0, 0 1 0, 0 0 1' skyAngle='0.25 1'"
      "    groundColor='1 1 1, 0 0 0' groundAngle='0.5' transparency='0.25'"
      "    frontUrl='&quot;front.png&quot;' backUrl='&quot;back.png&quot;'"
      "    leftUrl='&quot;left.png&quot;' rightUrl='&quot;right.png&quot;'"
      "    topUrl='&quot;top.jpg&quot;' bottomUrl='&quot;bottom.jpeg&quot;'/>"
      "<Background skyColor='0 0 0' frontUrl='&quot;ignored.png&quot;'/>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &scene = member(*json, "scenes").at(0);
  const auto &x3d = member(member(scene, "extras"), "x3d");
  const auto &bg = member(x3d, "background");
  CHECK(member(bg, "type").str() == "Background");
  CHECK(member(bg, "transparency").number == 0.25);
  const auto &skyAngle = member(bg, "skyAngle").array();
  REQUIRE(skyAngle.size() == 2);
  CHECK(skyAngle[0].number == 0.25);
  CHECK(skyAngle[1].number == 1);
  const auto &skyColor = member(bg, "skyColor").array();
  REQUIRE(skyColor.size() == 3);
  for (std::size_t i = 0; i < skyColor.size(); ++i)
    for (std::size_t j = 0; j < 3; ++j)
      CHECK(skyColor[i].at(j).number == (i == j ? 1 : 0));
  CHECK(member(bg, "groundAngle").at(0).number == 0.5);
  CHECK(member(bg, "groundColor").at(0).at(2).number == 1);
  const auto &clear = member(x3d, "clearColor").array();
  REQUIRE(clear.size() == 3);
  CHECK(clear[0].number == 1);
  CHECK(clear[1].number == 0);
  CHECK(clear[2].number == 0);
  const auto &faces = member(bg, "faces");
  const auto &images = member(*json, "images").array();
  REQUIRE(images.size() == 6);
  for (const auto &[face, uri] : {std::pair{"front", "front.png"}, {"back", "back.png"},
                                 {"left", "left.png"}, {"right", "right.png"},
                                 {"top", "top.jpg"}, {"bottom", "bottom.jpeg"}}) {
    const auto image = static_cast<std::size_t>(member(faces, face).number);
    CHECK(member(images.at(image), "uri").str() == uri);
  }
  CHECK(g.report.externalImages == 6);
  CHECK(!json->member("textures"));
}

TEST_CASE("glb: environment and first camera use the active layer's live binding") {
  const Glb g = exportScene(
      "<Background skyColor='1 0 0'/><Fog visibilityRange='10'/><Viewpoint DEF='Root'/>"
      "<LayerSet activeLayer='2' order='1 2'>"
      "  <Layer><Background skyColor='0 1 0'/><Fog visibilityRange='20'/><Viewpoint/></Layer>"
      "  <Layer><TextureBackground skyColor='0 0 1'/><Fog visibilityRange='30'/>"
      "    <GeoViewpoint description='Map' nearDistance='0.125' farDistance='900'/>"
      "  </Layer></LayerSet>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &env = member(member(member(*json, "scenes").at(0), "extras"), "x3d");
  CHECK(member(member(env, "background"), "type").str() == "TextureBackground");
  CHECK(member(env, "clearColor").at(2).number == 1);
  CHECK(member(member(env, "fog"), "visibilityRange").number == 30);
  const auto &camera = member(*json, "cameras").at(0);
  CHECK(member(camera, "name").str() == "Map");
  CHECK(member(member(camera, "perspective"), "znear").number == 0.125);
  CHECK(member(member(camera, "perspective"), "zfar").number == 900);
}

TEST_CASE("glb: exporting a background leaves its change available to the host") {
  auto doc = sdk::parseDocument("<X3D><Scene><Background DEF='Sky'/></Scene></X3D>",
                                sdk::Encoding::XML);
  auto session = sdk::RuntimeSession::create(std::move(doc));
  auto &ex = session->extractor();
  const auto frame = ex.fullSnapshot();
  (void)sdk::writeGlb(ex, frame.added);
  CHECK(ex.background().backgroundChanged);
  (void)sdk::writeGlb(ex, frame.added);
  CHECK_FALSE(ex.background().backgroundChanged);
  session->context().postEvent(session->scene().resolve("Sky").get(), "transparency", 0.5f);
  session->tick(1);
  const auto changed = sdk::gltfExtrasFrom(ex);
  REQUIRE(changed.background);
  CHECK(changed.background->transparency == 0.5f);
  CHECK(ex.background().backgroundChanged);
}

TEST_CASE("glb: panorama URLs use the first readable image and share its bytes") {
  sdk::GltfWriteOptions options;
  std::vector<std::string> asked;
  options.readImage = [&](const std::string &url, const std::string &) {
    asked.push_back(url);
    return url == "sky.JPG" ? std::string("\xff\xd8\xff-sky") : std::string{};
  };
  const Glb g = exportScene(
      "<Background frontUrl='\"missing.png\" \"sky.JPG\" \"unused.png\"' backUrl='\"sky.JPG\"'/>",
      options);
  CHECK(asked == std::vector<std::string>{"missing.png", "sky.JPG"});
  CHECK(g.report.embeddedImages == 1);
  CHECK(g.report.externalImages == 0);
  CHECK(g.bin.find("\xff\xd8\xff-sky") != std::string::npos);
  CHECK(has(g.json, "\"faces\":{\"front\":0,\"back\":0}"));
}

TEST_CASE("glb: decoded panorama pixels survive an unavailable PNG URL") {
  sdk::SessionOptions options;
  options.textureResolver = [](const std::string &url) {
    if (url == "available.gif")
      return sdk::TexturePixelResult::makeReady(sdk::TexturePixels{1, 1, {1, 2, 3, 255}});
    return sdk::TexturePixelResult::makeFailed();
  };
  auto doc = sdk::parseDocument(
      "<X3D><Scene><Background rightUrl='\"missing.png\" \"available.gif\"'/></Scene></X3D>",
      sdk::Encoding::XML);
  auto session = sdk::RuntimeSession::create(std::move(doc), options);
  const auto frame = session->fullSnapshot();
  sdk::GltfWriteReport report;
  const auto glb = sdk::writeGlb(session->extractor(), frame.added, {}, &report);
  CHECK(report.externalImages == 0);
  CHECK(report.embeddedImages == 1);
  CHECK(has(glb, "\"faces\":{\"right\":0}"));
}

TEST_CASE("glb: TextureBackground faces share the image pipeline") {
  const Glb g = exportScene(
      "<TextureBackground transparency='0.5'>"
      "  <PixelTexture containerField='frontTexture' image='1 1 3 0x123456'/>"
      "  <ImageTexture containerField='backTexture' url='&quot;back.png&quot;'/>"
      "  <MovieTexture containerField='leftTexture' url='&quot;movie.mp4&quot;'/>"
      "</TextureBackground>");
  CHECK(has(g.json, "\"background\":{\"type\":\"TextureBackground\""));
  CHECK(has(g.json, "\"transparency\":0.5,\"faces\":{\"front\":0,\"back\":1}"));
  CHECK(has(g.json, "\"images\":[{\"bufferView\":0,\"mimeType\":\"image/png\"},{\"uri\":\"back.png\"}]"));
  CHECK(g.bin.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0);
  CHECK(g.report.embeddedImages == 1);
  CHECK(g.report.externalImages == 1);
  CHECK(g.report.droppedTextures == 1);
}

TEST_CASE("glb: large finite scales retain a finite global and local fog range") {
  const Glb g = exportScene(
      "<Transform scale='1e20 1e20 1e20'><Fog visibilityRange='2'/>"
      "<LocalFog visibilityRange='3'/><LocalFog visibilityRange='1e20'/></Transform>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &scene = member(*json, "scenes").at(0);
  const auto &env = member(member(scene, "extras"), "x3d");
  CHECK(member(member(env, "fog"), "visibilityRange").number / 1e20 == doctest::Approx(2));
  const auto &node = member(*json, "nodes").at(0);
  const auto &locals = member(member(member(node, "extras"), "x3d"), "localFogs").array();
  CHECK(member(locals.at(0), "visibilityRange").number / 1e20 == doctest::Approx(3));
  CHECK(member(locals.at(1), "visibilityRange").number / std::numeric_limits<float>::max() ==
        doctest::Approx(1));
}

TEST_CASE("glb: bound Fog writes its exponential mode and world range") {
  const Glb g = exportScene(
      "<Transform scale='2 2 2'><Fog fogType='EXPONENTIAL' color='0.25 0.5 0.75'"
      " visibilityRange='15'/></Transform><Fog visibilityRange='200'/>");
  CHECK(has(g.json, "\"fog\":{\"fogType\":\"EXPONENTIAL\",\"color\":[0.25,0.5,0.75],"
                    "\"visibilityRange\":30}"));
  CHECK(count(g.json, "\"fogType\"") == 1);
}

TEST_CASE("glb: LocalFog extras follow enclosing placements and leave siblings outside") {
  const Glb g = exportScene(
      "<LocalFog visibilityRange='200'/>"
      "<Transform scale='2 2 2'>"
      "  <Group DEF='Scope'>"
      "    <LocalFog visibilityRange='20'/>"
      "    <LocalFog enabled='false' visibilityRange='99'/>"
      "    <Shape DEF='Inside'><Box/></Shape>"
      "    <Group DEF='Inner'><LocalFog fogType='EXPONENTIAL' visibilityRange='10'/>"
      "      <Shape DEF='Nested'><Box/></Shape>"
      "    </Group>"
      "  </Group>"
      "</Transform>"
      "<Transform translation='10 0 0'><Group USE='Scope'/></Transform>"
      "<Shape DEF='Outside'><Box/></Shape>"
      "<Group DEF='Empty'><LocalFog visibilityRange='55'/></Group>");
  const auto json = x3d::json::parseComplete(g.json);
  const auto &nodes = member(*json, "nodes").array();
  const auto &scene = member(*json, "scenes").at(0);
  auto fogsOf = [](const x3d::json::Value &owner) {
    return member(member(member(owner, "extras"), "x3d"), "localFogs").array();
  };
  REQUIRE(fogsOf(scene).size() == 1);
  CHECK(member(fogsOf(scene)[0], "visibilityRange").number == 200);
  const auto &roots = member(scene, "nodes").array();
  REQUIRE(roots.size() == 4);
  for (std::size_t i = 0; i < 2; ++i) {
    const auto &scope = nodes.at(static_cast<std::size_t>(roots[i].number));
    CHECK(member(scope, "name").str() == "Scope");
    const auto &fogs = fogsOf(scope);
    REQUIRE(fogs.size() == 1);
    CHECK(member(fogs[0], "visibilityRange").number == (i == 0 ? 40 : 20));
    const auto &children = member(scope, "children").array();
    REQUIRE(children.size() == 2);
    CHECK(member(nodes.at(static_cast<std::size_t>(children[0].number)), "name").str() == "Inside");
    const auto &inner = nodes.at(static_cast<std::size_t>(children[1].number));
    CHECK(member(inner, "name").str() == "Inner");
    CHECK(member(fogsOf(inner).at(0), "fogType").str() == "EXPONENTIAL");
    CHECK(member(fogsOf(inner).at(0), "visibilityRange").number == (i == 0 ? 20 : 10));
  }
  const auto &outside = nodes.at(static_cast<std::size_t>(roots[2].number));
  CHECK(member(outside, "name").str() == "Outside");
  CHECK(!outside.member("extras"));
  const auto &empty = nodes.at(static_cast<std::size_t>(roots[3].number));
  CHECK(member(empty, "name").str() == "Empty");
  CHECK(member(fogsOf(empty).at(0), "visibilityRange").number == 55);
}

TEST_CASE("glb: reference lists and collision proxies create no extra fog placements") {
  const Glb g = exportScene(
      "<Collision><Group containerField='proxy'><LocalFog visibilityRange='80'/></Group>"
      "<Shape><Box/></Shape></Collision>"
      "<MetadataSet><LocalFog containerField='value' visibilityRange='90'/></MetadataSet>"
      "<HAnimHumanoid><HAnimJoint DEF='J' containerField='skeleton'>"
      "<HAnimSegment><LocalFog visibilityRange='12'/><Shape><Box/></Shape></HAnimSegment>"
      "</HAnimJoint><HAnimJoint USE='J' containerField='joints'/></HAnimHumanoid>");
  CHECK(count(g.json, "\"localFogs\"") == 1);
  CHECK(has(g.json, "\"visibilityRange\":12"));
  const auto json = x3d::json::parseComplete(g.json);
  const auto &scene = member(*json, "scenes").at(0);
  CHECK_FALSE(scene.member("extras"));
}

TEST_CASE("glb: a fog scope keeps a static light's extracted world pose") {
  const Glb g = exportScene(
      "<Viewpoint position='10 0 0'/>"
      "<Group DEF='Scope'><LocalFog visibilityRange='20'/>"
      "  <Billboard><PointLight location='0 0 2'/></Billboard>"
      "</Group>");
  REQUIRE(g.report.lights == 1);
  const auto json = x3d::json::parseComplete(g.json);
  const auto &nodes = member(*json, "nodes").array();
  const auto &scope = nodes.at(0);
  CHECK(member(scope, "name").str() == "Scope");
  const auto light = static_cast<std::size_t>(member(scope, "children").at(0).number);
  const auto &p = member(nodes.at(light), "translation").array();
  CHECK(p.at(0).number == doctest::Approx(2));
  CHECK(std::fabs(p.at(2).number) < 1e-6);
}

TEST_CASE("glb: a scene with no viewpoint or light writes neither section") {
  const Glb g = exportScene("<Shape><Box/></Shape>");
  CHECK(g.report.cameras == 0);
  CHECK(g.report.lights == 0);
  CHECK(!has(g.json, "\"cameras\""));
  CHECK(!has(g.json, "\"extras\""));
  CHECK(!has(g.json, "KHR_lights_punctual"));
}

// An unlit X3D surface takes its colour from the emissive colour and texture:
// an Appearance with a texture and no Material (§12.2.5), or
// UnlitMaterial.emissiveTexture. KHR_materials_unlit reads the base colour.
TEST_CASE("glb: textures on unlit surfaces are the base colour texture") {
  const Glb g = exportScene(
      "<Shape><Appearance><ImageTexture url='\"photo.jpg\"'/></Appearance>"
      "  <Box/></Shape>"
      "<Shape><Appearance><PixelTexture image='1 1 3 0x00FF00'/></Appearance>"
      "  <Box/></Shape>"
      "<Shape><Appearance><UnlitMaterial emissiveColor='1 0 0'>"
      "  <ImageTexture containerField='emissiveTexture' url='\"glow.png\"'/>"
      "  <ImageTexture containerField='normalTexture' url='\"n.png\"'/>"
      "</UnlitMaterial></Appearance><Box/></Shape>");
  CHECK(g.report.textures == 3);
  CHECK(g.report.droppedTextures == 0);
  CHECK(g.report.unmappedTextureSlots == 1); // the unlit shape's normal map
  CHECK(g.report.embeddedImages == 1);
  CHECK(g.report.externalImages == 2);
  CHECK(count(g.json, "\"baseColorTexture\"") == 3);
  CHECK(count(g.json, "KHR_materials_unlit\":{}") == 3);
  CHECK(!has(g.json, "\"emissiveTexture\""));
  CHECK(!has(g.json, "\"normalTexture\""));
  CHECK(has(g.json, "\"baseColorFactor\":[1,0,0,1]"));
  CHECK(has(g.json, "{\"uri\":\"photo.jpg\"}"));
  CHECK(has(g.json, "{\"uri\":\"glow.png\"}"));
}

TEST_CASE("glb: out-of-range material values are clamped to valid glTF") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material diffuseColor='2 -1 0.5' transparency='-3'/>"
      "</Appearance><Box/></Shape>"
      "<Shape><Appearance><PhysicalMaterial metallic='4' roughness='-2'/>"
      "</Appearance><Box/></Shape>");
  CHECK(has(g.json, "\"baseColorFactor\":[1,0,0.5,1]"));
  CHECK(has(g.json, "\"metallicFactor\":1,\"roughnessFactor\":0"));
}

TEST_CASE("glb: readImage embeds PNG and JPEG files and falls back to the url") {
  sdk::GltfWriteOptions options;
  std::vector<std::string> asked;
  options.readImage = [&](const std::string &url, const std::string &) {
    asked.push_back(url);
    if (url == "a.png") return std::string("\x89PNG\r\n\x1a\n-png-bytes-", 19);
    if (url == "b.jpg") return std::string("\xFF\xD8\xFF-jpeg-bytes-");
    if (url == "liar.png") return std::string("GIF89a not what it says");
    return std::string();
  };
  const std::string shape = "<Shape><Appearance><Material/><ImageTexture url='\"";
  const Glb g = exportScene(shape + "a.png\"'/></Appearance><Box/></Shape>" +
                            shape + "b.jpg\"'/></Appearance><Sphere/></Shape>" +
                            shape + "a.png\"'/></Appearance><Cone/></Shape>" +
                            shape + "liar.png\"'/></Appearance><Cylinder/></Shape>" +
                            shape + "gone.png\"'/></Appearance><Box/></Shape>",
                            options);
  CHECK(g.report.embeddedImages == 2); // a.png once, b.jpg
  CHECK(g.report.externalImages == 2); // liar.png, gone.png
  CHECK(count(g.json, "\"mimeType\":\"image/png\"") == 1);
  CHECK(count(g.json, "\"mimeType\":\"image/jpeg\"") == 1);
  CHECK(has(g.json, "{\"uri\":\"liar.png\"}"));
  CHECK(has(g.json, "{\"uri\":\"gone.png\"}"));
  CHECK(has(g.bin, "-png-bytes-"));
  CHECK(has(g.bin, "-jpeg-bytes-"));
  CHECK(std::count(asked.begin(), asked.end(), "a.png") == 1); // read once
}

namespace {
const char *kAnimated =
    "<Transform translation='10 0 0'>"
    "  <Transform DEF='Spin' translation='1 2 3' center='0 1 0'>"
    "    <Transform translation='0 0 1'><Shape DEF='A'><Box/></Shape></Transform>"
    "  </Transform></Transform>"
    "<Transform translation='-5 0 0'><Transform USE='Spin'/></Transform>"
    "<Shape DEF='Still'><Cone/></Shape>"
    "<TimeSensor DEF='Clock' cycleInterval='4' loop='true'/>"
    "<OrientationInterpolator DEF='Rot' key='0 0.5 1' "
    "  keyValue='0 1 0 0  0 1 0 3.14159265  0 1 0 0'/>"
    "<PositionInterpolator DEF='Pos' key='0 0.5 0.5 1' "
    "  keyValue='1 2 3  1 4 3  0 0 0  1 2 3'/>"
    "<ColorInterpolator DEF='Col' key='0 1' keyValue='1 0 0 0 1 0'/>"
    "<Material DEF='M'/>"
    "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Rot' toField='set_fraction'/>"
    "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Pos' toField='set_fraction'/>"
    "<ROUTE fromNode='Rot' fromField='value_changed' toNode='Spin' toField='set_rotation'/>"
    "<ROUTE fromNode='Pos' fromField='value_changed' toNode='Spin' toField='translation'/>"
    "<ROUTE fromNode='Col' fromField='value_changed' toNode='M' toField='diffuseColor'/>";

// The floats of the accessor with index `accessor`, read through the JSON by
// position: accessors are written in order, each over its own buffer view.
std::vector<float> floatsAt(const Glb &g, std::size_t byteOffset, std::size_t n) {
  std::vector<float> out(n);
  REQUIRE(byteOffset + n * 4 <= g.bin.size());
  std::memcpy(out.data(), g.bin.data() + byteOffset, n * 4);
  return out;
}
} // namespace

TEST_CASE("glb: an interpolator-driven Transform becomes an animated node") {
  const Glb g = exportScene(kAnimated);
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 4); // rotation + translation, two placements
  CHECK(g.report.skippedAnimationRoutes == 0);
  // The ColorInterpolator drives a Material no exported shape uses.
  CHECK(g.report.skippedAnimationChannels == 1);
  CHECK(g.report.nodes == 3);

  // The plain Transform above Spin is a matrix node; Spin is TRS with the
  // centre folded into the translation and undone by a child.
  CHECK(has(g.json, "{\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,10,0,0,1],\"children\":[1]}"));
  CHECK(count(g.json, "{\"name\":\"Spin\",\"translation\":[1,3,3],"
                      "\"rotation\":[0,0,0,1],\"scale\":[1,1,1],\"children\":[") == 2);
  CHECK(count(g.json, "{\"translation\":[0,-1,0],\"children\":[") == 2);
  // The shape below keeps the plain Transform between it and Spin.
  CHECK(count(g.json, "\"name\":\"A\",\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,1,1]") == 2);
  // The unanimated shape is still a root with no parent.
  CHECK(has(g.json, "\"name\":\"Still\"}"));

  CHECK(has(g.json, "\"animations\":[{\"name\":\"Clock\",\"channels\":["));
  CHECK(count(g.json, "\"path\":\"rotation\"") == 2);
  CHECK(count(g.json, "\"path\":\"translation\"") == 2);
  CHECK(count(g.json, "\"interpolation\":\"LINEAR\"") == 2);
  // Sample data is not vertex data: its buffer views carry no target.
  CHECK(count(g.json, "\"type\":\"SCALAR\",\"min\":[0],\"max\":[4]") == 2);

  // The samples are the last four views: translation times, translation
  // values, rotation times, rotation values.
  const std::size_t rotT = 3 * 4, rotV = 3 * 16, posT = 4 * 4, posV = 4 * 12;
  const std::size_t end = g.bin.size() - rotV - rotT;
  const auto times = floatsAt(g, end - posV - posT, 4);
  CHECK(times[0] == 0.0f);
  CHECK(times[1] == 2.0f);          // key 0.5 x cycleInterval 4
  CHECK(times[2] > 2.0f);           // the repeated key, nudged forward
  CHECK(times[2] < 2.0001f);
  CHECK(times[3] == 4.0f);
  const auto positions = floatsAt(g, end - posV, 12);
  CHECK(positions[1] == 3.0f);      // y: 2 + centre 1
  CHECK(positions[4] == 5.0f);
  CHECK(positions[7] == 1.0f);      // 0 + centre 1
  const auto quats = floatsAt(g, g.bin.size() - rotV, 12);
  CHECK(quats[3] == doctest::Approx(1.0f));  // no rotation
  CHECK(std::fabs(quats[5]) == doctest::Approx(1.0f)); // half turn about Y
  CHECK(quats[7] == doctest::Approx(0.0f).epsilon(1e-6));
  CHECK(quats[11] == doctest::Approx(1.0f));
  (void)rotT;
}

TEST_CASE("glb: scaleOrientation on an animated Transform uses helper nodes") {
  const Glb g = exportScene(
      "<Transform DEF='Arm' scaleOrientation='0 0 1 0.5' scale='1 3 1' center='1 0 0'>"
      "  <Shape><Sphere/></Shape></Transform>"
      "<PositionInterpolator DEF='Scl' key='0 1' keyValue='1 3 1  2 1 2'/>"
      "<ROUTE fromNode='Scl' fromField='value_changed' toNode='Arm' toField='scale'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 1);
  // trs { T + C, R } -> scale { SR, S } -> tail { SR^-1(-C), SR^-1 } -> mesh
  CHECK(has(g.json, "{\"name\":\"Arm\",\"translation\":[1,0,0],"
                    "\"rotation\":[0,0,0,1],\"children\":[1]}"));
  CHECK(has(g.json, "{\"rotation\":[0,0,0.247403959,0.968912422],"
                    "\"scale\":[1,3,1],\"children\":[2]}"));
  CHECK(has(g.json, "{\"translation\":[-0.87758255,0.47942555,0],"
                    "\"rotation\":[0,0,-0.247403959,0.968912422],\"children\":[3]}"));
  // The scale channel aims at the node that carries the scale.
  CHECK(has(g.json, "\"target\":{\"node\":1,\"path\":\"scale\"}"));
  // No TimeSensor: an unnamed animation one second long.
  CHECK(has(g.json, "\"animations\":[{\"channels\":["));
  CHECK(has(g.json, "\"max\":[1]"));
}

TEST_CASE("glb: animation that cannot be exported is counted, not written") {
  const Glb g = exportScene(
      "<Transform DEF='Hidden'/><Shape><Box/></Shape>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='0 0 0 1 1 1'/>"
      "<PositionInterpolator DEF='Bad' key='0 1' keyValue='0 0 0'/>"
      "<Transform DEF='T'><Shape><Cone/></Shape></Transform>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Hidden' toField='translation'/>"
      "<ROUTE fromNode='Bad' fromField='value_changed' toNode='T' toField='translation'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='T' toField='bboxCenter'/>");
  CHECK(g.report.animations == 0);
  CHECK(g.report.skippedAnimationChannels == 1); // Hidden has no shape under it
  CHECK(g.report.skippedAnimationRoutes == 2);   // short keyValue; bboxCenter
  CHECK(!has(g.json, "\"animations\""));
  CHECK(!has(g.json, "\"children\""));
}

TEST_CASE("glb: cameras and lights ride animated Transforms") {
  const Glb g = exportScene(
      "<Transform translation='0 5 0'>"
      "  <Transform DEF='Arm' translation='1 0 0'>"
      "    <Transform translation='0 0 2'>"
      "      <Viewpoint DEF='Cam' position='0 0 3'/>"
      "      <SpotLight DEF='Lamp' location='0 1 0' direction='0 -1 0'/>"
      "    </Transform>"
      "    <DirectionalLight direction='1 0 0'/>"
      "  </Transform></Transform>"
      "<PointLight DEF='Fixed' location='7 0 0'/>"
      "<Shape><Box/></Shape>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='1 0 0 4 0 0'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Arm' toField='translation'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 1);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.cameras == 1);
  CHECK(g.report.lights == 3);
  // The camera is a child of Arm carrying what lies between: the plain
  // Transform and its own position.
  CHECK(has(g.json, "{\"camera\":0,\"name\":\"Cam\","
                    "\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,5,1]}"));
  // The spot light keeps its local placement under a node for the plain
  // Transform; the directional light hangs straight off Arm.
  CHECK(has(g.json, "{\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,2,1],\"children\":["));
  CHECK(has(g.json, "\"name\":\"Lamp\",\"translation\":[0,1,0],\"rotation\":["));
  // The light outside the animated branch is still a world-space root.
  CHECK(has(g.json, "{\"extensions\":{\"KHR_lights_punctual\":{\"light\":2}},"
                    "\"translation\":[7,0,0]}"));
  // Arm has three children (camera, lamp frame, directional light) besides
  // nothing else: no shape sits under it.
  CHECK(has(g.json, "{\"name\":\"Arm\",\"translation\":[1,0,0],\"rotation\":[0,0,0,1],"
                    "\"scale\":[1,1,1],\"children\":["));
}

TEST_CASE("glb: a Viewpoint's pose and a light's location animate") {
  const Glb g = exportScene(
      "<Transform translation='0 0 -4'>"
      "  <Viewpoint DEF='Fly' position='0 1 0' orientation='0 1 0 1.5707963'/>"
      "  <PointLight DEF='Bulb' location='0 2 0'/>"
      "</Transform>"
      "<OrthoViewpoint DEF='Still'/>"
      "<SpotLight DEF='Aim'/>"
      "<Shape><Box/></Shape>"
      "<TimeSensor DEF='Tour' cycleInterval='10'/>"
      "<PositionInterpolator DEF='P' key='0 1' keyValue='0 1 0 0 1 9'/>"
      "<OrientationInterpolator DEF='O' key='0 1' keyValue='0 1 0 0 0 1 0 1'/>"
      "<ROUTE fromNode='Tour' fromField='fraction_changed' toNode='P' toField='set_fraction'/>"
      "<ROUTE fromNode='Tour' fromField='fraction_changed' toNode='O' toField='set_fraction'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Fly' toField='set_position'/>"
      "<ROUTE fromNode='O' fromField='value_changed' toNode='Fly' toField='set_orientation'/>"
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Bulb' toField='location'/>"
      // No glTF property: a light's attenuation.
      "<ROUTE fromNode='P' fromField='value_changed' toNode='Aim' toField='attenuation'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.animationChannels == 3);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.skippedAnimationRoutes == 1);
  CHECK(has(g.json, "\"animations\":[{\"name\":\"Tour\""));
  // Both sit under one-off nodes for the enclosing Transform, as TRS nodes.
  CHECK(count(g.json, "{\"matrix\":[1,0,0,0,0,1,0,0,0,0,1,0,0,0,-4,1],\"children\":[") == 2);
  CHECK(has(g.json, "\"name\":\"Fly\",\"translation\":[0,1,0],\"rotation\":[0,0.70710"));
  CHECK(has(g.json, "\"name\":\"Bulb\",\"translation\":[0,2,0]}"));
  CHECK(count(g.json, "\"path\":\"translation\"") == 2);
  CHECK(count(g.json, "\"path\":\"rotation\"") == 1);
  // The untouched viewpoint and light stay plain roots.
  CHECK(has(g.json, "\"name\":\"Still\",\"matrix\":["));
}

TEST_CASE("glb: material colours and transparency animate through pointers") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material DEF='M' diffuseColor='1 0 0' transparency='0'/>"
      "</Appearance><Box/></Shape>"
      // Same values, not animated: stays a separate glTF material.
      "<Shape><Appearance><Material diffuseColor='1 0 0'/></Appearance><Sphere/></Shape>"
      "<TimeSensor DEF='Fade' cycleInterval='2'/>"
      "<ColorInterpolator DEF='C' key='0 1' keyValue='1 0 0 0 0 1'/>"
      "<ScalarInterpolator DEF='T' key='0 0.5 1' keyValue='0 0.5 1'/>"
      "<ScalarInterpolator DEF='E' key='0 1' keyValue='0 1'/>"
      "<ROUTE fromNode='Fade' fromField='fraction_changed' toNode='C' toField='set_fraction'/>"
      "<ROUTE fromNode='Fade' fromField='fraction_changed' toNode='T' toField='set_fraction'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='M' toField='diffuseColor'/>"
      "<ROUTE fromNode='T' fromField='value_changed' toNode='M' toField='transparency'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='M' toField='emissiveColor'/>");
  CHECK(g.report.animations == 1);
  CHECK(g.report.materials == 2);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.skippedAnimationRoutes == 0);
  // Colour and transparency share baseColorFactor: one VEC4 channel.
  CHECK(g.report.pointerChannels == 2);
  CHECK(has(g.json, "\"extensionsUsed\":[\"KHR_animation_pointer\"]"));
  CHECK(has(g.json, "\"pointer\":\"/materials/0/pbrMetallicRoughness/baseColorFactor\""));
  CHECK(has(g.json, "\"pointer\":\"/materials/0/emissiveFactor\""));
  // The animated material blends and writes its (black) emissive factor.
  CHECK(has(g.json, "\"emissiveFactor\":[0,0,0],\"alphaMode\":\"BLEND\""));
  // HSV colours are densified: 8 steps per key interval; the transparency
  // keys (0, 1, 2 s) fall on that grid, so 9 samples over 2 s.
  CHECK(has(g.json, "\"count\":9,\"type\":\"SCALAR\",\"min\":[0],\"max\":[2]"));
  CHECK(has(g.json, "\"count\":9,\"type\":\"VEC4\""));

  // The VEC4 output is the first sampler's: red opaque, through magenta
  // (HSV), to blue fully transparent.
  const std::size_t times = 9 * 4;
  const std::size_t vec4 = 9 * 16, vec3 = 9 * 12;
  const auto v = floatsAt(g, g.bin.size() - vec3 - times - vec4, 36);
  CHECK(v[0] == 1.0f);
  CHECK(v[2] == 0.0f);
  CHECK(v[3] == 1.0f);
  CHECK(v[16] == doctest::Approx(1.0f)); // middle sample: magenta, half alpha
  CHECK(v[18] == doctest::Approx(1.0f));
  CHECK(v[19] == doctest::Approx(0.5f));
  CHECK(v[34] == 1.0f);
  CHECK(v[35] == 0.0f);
}

TEST_CASE("glb: physical material, light and camera properties animate") {
  const Glb g = exportScene(
      "<Shape><Appearance><PhysicalMaterial DEF='P' metallic='0' roughness='1'/>"
      "</Appearance><Box/></Shape>"
      "<SpotLight DEF='S' beamWidth='0.2' cutOffAngle='0.5' radius='10'/>"
      "<DirectionalLight DEF='D'/>"
      "<Viewpoint DEF='V'/>"
      "<TimeSensor DEF='Clock' cycleInterval='4'/>"
      "<ScalarInterpolator DEF='A' key='0 1' keyValue='0 1'/>"
      "<ScalarInterpolator DEF='Cone' key='0 1' keyValue='0.5 2'/>"
      "<ColorInterpolator DEF='Col' key='0 1' keyValue='1 1 1 1 0 0'/>"
      "<PositionInterpolator DEF='Dir' key='0 1' keyValue='0 0 -1 1 0 0'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='A' toField='set_fraction'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='P' toField='metallic'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='P' toField='roughness'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='S' toField='intensity'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='S' toField='radius'/>"
      "<ROUTE fromNode='Cone' fromField='value_changed' toNode='S' toField='cutOffAngle'/>"
      "<ROUTE fromNode='Col' fromField='value_changed' toNode='S' toField='color'/>"
      "<ROUTE fromNode='Dir' fromField='value_changed' toNode='D' toField='direction'/>"
      "<ROUTE fromNode='A' fromField='value_changed' toNode='V' toField='fieldOfView'/>");
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(has(g.json, "/materials/0/pbrMetallicRoughness/metallicFactor"));
  CHECK(has(g.json, "/materials/0/pbrMetallicRoughness/roughnessFactor"));
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/intensity"));
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/range"));
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/color"));
  // A moving cutoff clamps the beam width with it: both cone angles move.
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/spot/innerConeAngle"));
  CHECK(has(g.json, "/extensions/KHR_lights_punctual/lights/0/spot/outerConeAngle"));
  CHECK(has(g.json, "\"pointer\":\"/cameras/0/perspective/yfov\""));
  // The directional light's direction turns its node.
  CHECK(count(g.json, "\"path\":\"rotation\"") == 1);
  CHECK(g.report.pointerChannels == 8);
  CHECK(g.report.animationChannels == 9);
}

TEST_CASE("glb: an animated centre and scaleOrientation move the helper nodes") {
  const Glb g = exportScene(
      "<Transform DEF='Pivot'><Shape><Box/></Shape></Transform>"
      "<PositionInterpolator DEF='C' key='0 1' keyValue='0 0 0 0 2 0'/>"
      "<OrientationInterpolator DEF='SO' key='0 1' keyValue='0 0 1 0 0 0 1 1'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='Pivot' toField='center'/>"
      "<ROUTE fromNode='SO' fromField='value_changed' toNode='Pivot' toField='scaleOrientation'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.skippedAnimationChannels == 0);
  // Zero at export time, but animated: trs -> scale -> tail helpers exist.
  CHECK(has(g.json, "{\"name\":\"Pivot\",\"translation\":[0,0,0],"
                    "\"rotation\":[0,0,0,1],\"children\":[1]}"));
  // trs translation (T + C), scale rotation (SR), tail rotation (SR^-1) and
  // tail translation (SR^-1(-C)).
  CHECK(g.report.animationChannels == 4);
  CHECK(has(g.json, "\"target\":{\"node\":0,\"path\":\"translation\"}"));
  CHECK(has(g.json, "\"target\":{\"node\":1,\"path\":\"rotation\"}"));
  CHECK(has(g.json, "\"target\":{\"node\":2,\"path\":\"rotation\"}"));
  CHECK(has(g.json, "\"target\":{\"node\":2,\"path\":\"translation\"}"));
  // The tail translation is a rotated vector, so it is densified.
  CHECK(has(g.json, "\"count\":9,\"type\":\"VEC3\""));
}

TEST_CASE("glb: spline and squad interpolators are sampled") {
  const Glb g = exportScene(
      "<Transform DEF='Path'><Shape><Box/></Shape></Transform>"
      "<SplinePositionInterpolator DEF='S' key='0 0.5 1' keyValue='0 0 0 1 1 0 2 0 0'/>"
      "<SquadOrientationInterpolator DEF='Q' key='0 0.5 1' "
      "  keyValue='0 1 0 0 0 1 0 1 0 1 0 2'/>"
      "<ROUTE fromNode='S' fromField='value_changed' toNode='Path' toField='translation'/>"
      "<ROUTE fromNode='Q' fromField='value_changed' toNode='Path' toField='rotation'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.animationChannels == 2);
  // Two key intervals of 8 steps each, plus the last key.
  CHECK(count(g.json, "\"count\":17,\"type\":\"SCALAR\"") == 2);
}

TEST_CASE("glb: a colour animation on a shape with vertex colours is skipped") {
  const Glb g = exportScene(
      "<Shape><Appearance><Material DEF='M'/></Appearance>"
      "<IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate point='0 0 0 1 0 0 0 1 0'/>"
      "<Color color='1 0 0 0 1 0 0 0 1'/></IndexedFaceSet></Shape>"
      "<ColorInterpolator DEF='C' key='0 1' keyValue='1 0 0 0 1 0'/>"
      "<ROUTE fromNode='C' fromField='value_changed' toNode='M' toField='diffuseColor'/>");
  CHECK(g.report.animations == 0);
  CHECK(g.report.skippedAnimationChannels == 1);
}

TEST_CASE("glb: NURBS curve interpolators are sampled along the curve") {
  const Glb g = exportScene(
      "<Transform DEF='Car'><Shape><Box/></Shape></Transform>"
      "<NurbsPositionInterpolator DEF='N' order='3'>"
      "  <Coordinate containerField='controlPoint' point='0 0 0 1 2 0 2 0 0'/>"
      "</NurbsPositionInterpolator>"
      "<NurbsOrientationInterpolator DEF='O' order='3'>"
      "  <Coordinate containerField='controlPoint' point='0 0 0 1 2 0 2 0 0'/>"
      "</NurbsOrientationInterpolator>"
      "<ROUTE fromNode='N' fromField='value_changed' toNode='Car' toField='translation'/>"
      "<ROUTE fromNode='O' fromField='value_changed' toNode='Car' toField='rotation'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.animationChannels == 2);
  CHECK(count(g.json, "\"count\":65,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1]") == 2);
  // The curve starts at its first control point and ends at its last.
  CHECK(has(g.json, "\"count\":65,\"type\":\"VEC3\""));
}

TEST_CASE("glb: a GeoPositionInterpolator's local position is sampled") {
  const Glb g = exportScene(
      "<Transform DEF='Plane'><Shape><Box/></Shape></Transform>"
      "<GeoPositionInterpolator DEF='G' geoSystem='\"GD\" \"WE\"' key='0 1' "
      "  keyValue='0 0 0 0 1 0'/>"
      "<ROUTE fromNode='G' fromField='value_changed' toNode='Plane' toField='translation'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.animationChannels == 1);
  CHECK(has(g.json, "\"count\":9,\"type\":\"SCALAR\""));
}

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

namespace {
// Two joints in a chain with a v2 binding; vertex 4 has five influences and
// vertex 5 none.
const char *kHumanoid =
    "<HAnimHumanoid DEF='Hum' name='Performer' loa='2' version='2.1' translation='0 0.5 0' "
    "  jointBindingRotations='0 0 1 0.1'>"
    "<Coordinate DEF='Skin' containerField='skinCoord' "
    "  point='0 0 0 1 0 0 0 1 0 1 1 0 0 2 0 1 2 0'/>"
    "<HAnimJoint DEF='hip' containerField='joints' name='pelvis/main' center='0 1 0' "
    "  skinCoordIndex='0 1 4' skinCoordWeight='1 0.5 0.2'/>"
    "<HAnimJoint DEF='knee' containerField='joints' name='knee' center='0 0.5 0' "
    "  skinCoordIndex='1 2 3 4' skinCoordWeight='0.5 1 1 0.2'>"
    "  <HAnimDisplacer DEF='bulge' containerField='displacers' name='bulge' "
    "    coordIndex='2' displacements='0 0 0.5' weight='0.3'/></HAnimJoint>"
    "<HAnimJoint DEF='a' containerField='joints' skinCoordIndex='4' skinCoordWeight='0.2'/>"
    "<HAnimJoint DEF='b' containerField='joints' name='b' skinCoordIndex='4' skinCoordWeight='0.2'/>"
    "<HAnimJoint DEF='c' containerField='joints' name='c' skinCoordIndex='4' skinCoordWeight='0.2'/>"
    "<HAnimJoint USE='hip' containerField='skeleton'/>"
    "<Shape containerField='skin'><Appearance><Material/></Appearance>"
    "  <IndexedFaceSet coordIndex='0 1 3 2 -1 2 3 5 4 -1' solid='false'>"
    "  <Coordinate USE='Skin'/></IndexedFaceSet></Shape>";
} // namespace

TEST_CASE("glb: a skinned humanoid becomes a glTF skin") {
  const Glb g = exportScene(std::string(kHumanoid) + "</HAnimHumanoid>");
  CHECK(g.report.skins == 1);
  CHECK(g.report.staticSkins == 0);
  // Joint 0 is the humanoid's frame, then the five palette joints.
  const auto json = x3d::json::parseComplete(g.json);
  REQUIRE(json->member("nodes"));
  REQUIRE(json->member("skins"));
  const auto &nodes = json->member("nodes")->array();
  const auto *skin = &json->member("skins")->at(0);
  REQUIRE(skin->member("joints"));
  const auto &joints = skin->member("joints")->array();
  REQUIRE(skin->member("skeleton"));
  REQUIRE(joints.size() == 6);
  const auto root = static_cast<std::size_t>(skin->member("skeleton")->number);
  CHECK(joints[0].number == static_cast<double>(root));
  const auto *extras = nodes.at(root).member("extras");
  REQUIRE(extras);
  const auto *x3d = extras->member("x3d");
  REQUIRE(x3d);
  const auto *identity = x3d->member("hanim");
  REQUIRE(identity);
  REQUIRE(identity->member("name"));
  REQUIRE(identity->member("loa"));
  REQUIRE(identity->member("version"));
  CHECK(identity->member("name")->str() == "Performer");
  CHECK(identity->member("loa")->number == 2);
  CHECK(identity->member("version")->str() == "2.1");
  const auto *jointNames = identity->member("jointNames");
  REQUIRE(jointNames);
  CHECK(jointNames->object().size() == 5);
  const std::vector<std::string> expected{"pelvis/main", "knee", "a", "b", "c"};
  for (std::size_t i = 1; i < joints.size(); ++i) {
    const auto index = static_cast<std::size_t>(joints[i].number);
    const auto *exportedName = nodes.at(index).member("name");
    const auto *mappedName = jointNames->member(std::to_string(index));
    REQUIRE(exportedName);
    REQUIRE(mappedName);
    CHECK(exportedName->str() == expected[i - 1]);
    CHECK(mappedName->str() == expected[i - 1]);
  }
  CHECK(has(g.json, "\"count\":6,\"type\":\"MAT4\""));
  // Five influences need two JOINTS/WEIGHTS sets.
  CHECK(has(g.json, "\"JOINTS_0\":"));
  CHECK(has(g.json, "\"JOINTS_1\":"));
  CHECK(has(g.json, "\"WEIGHTS_1\":"));
  CHECK(!has(g.json, "\"JOINTS_2\":"));
  CHECK(has(g.json, "\"componentType\":5121,\"count\":12,\"type\":\"VEC4\""));
  // The Joint displacer is a morph target at its current weight.
  CHECK(has(g.json, "\"weights\":[0.300000012]"));
  // The skinned mesh node is a root with no transform of its own.
  CHECK(has(g.json, "{\"mesh\":0,\"skin\":0,\"name\":\"Hum\"}"));
}

TEST_CASE("glb: bindings sharing a skin frame write one identity marker") {
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(
      std::string("<X3D profile='Full' version='4.0'><Scene>") + kHumanoid +
      "</HAnimHumanoid></Scene></X3D>", sdk::Encoding::XML));
  const auto snapshot = session->fullSnapshot();
  REQUIRE(snapshot.added.size() == 1);
  auto first = session->extractor().item(snapshot.added.front());
  REQUIRE(first.skin);
  REQUIRE(first.skin->binding);
  auto second = first;
  auto binding = std::make_shared<x3d::runtime::hanim::SkinBinding>(*first.skin->binding);
  second.skin->binding = binding;
  sdk::GltfWriteReport report;
  SUBCASE("two palettes share the same frame node") {
    const auto glb = sdk::writeGlb({&first, &second}, {}, {}, &report);
    CHECK(report.skins == 2);
    const auto json = glb.substr(20, u32(glb, 12));
    CHECK(count(json, "\"hanim\"") == 1);
    const auto parsed = x3d::json::parseComplete(json);
    const auto &skins = parsed->member("skins")->array();
    REQUIRE(skins.size() == 2);
    CHECK(skins[0].member("skeleton")->number == skins[1].member("skeleton")->number);
  }
  SUBCASE("incomplete ancestor path uses the static mesh") {
    second.path = {first.path.back(), binding->humanoid};
    sdk::writeGlb({&second}, {}, {}, &report);
    CHECK(report.skins == 0);
    CHECK(report.staticSkins == 1);
  }
  SUBCASE("non-joint palette entry uses the static mesh") {
    binding->joints.front() = binding->humanoid;
    sdk::writeGlb({&second}, {}, {}, &report);
    CHECK(report.skins == 0);
    CHECK(report.staticSkins == 1);
  }
}

TEST_CASE("glb: joint interpolators, displacer weights and HAnimMotion animate") {
  const Glb g = exportScene(
      std::string(kHumanoid) +
      "<HAnimMotion DEF='Walk' containerField='motions' joints='knee' "
      "  channels='2 Zrotation Xposition' values='0 0  90 1  180 2' "
      "  frameDuration='0.5' loop='true'/>"
      "<HAnimMotion DEF='Off' containerField='motions' enabled='false' joints='knee' "
      "  channels='1 Xposition' values='0 1' frameDuration='0.5'/></HAnimHumanoid>"
      "<TimeSensor DEF='Clock' cycleInterval='2'/>"
      "<OrientationInterpolator DEF='Bend' key='0 1' keyValue='0 0 1 0 0 0 1 1'/>"
      "<ScalarInterpolator DEF='Puff' key='0 1' keyValue='0 1'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Bend' toField='set_fraction'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Puff' toField='set_fraction'/>"
      "<ROUTE fromNode='Bend' fromField='value_changed' toNode='hip' toField='rotation'/>"
      "<ROUTE fromNode='Puff' fromField='value_changed' toNode='bulge' toField='weight'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.skippedAnimationChannels == 0);
  CHECK(g.report.animations == 2);
  CHECK(g.report.skippedMotions == 1); // Off is disabled
  // The motion: frames 0, 1, 2 and a hold key, STEP, named by its DEF.
  CHECK(has(g.json, "\"name\":\"Walk\""));
  CHECK(count(g.json, "\"interpolation\":\"STEP\"") == 2); // translation, rotation
  CHECK(has(g.json, "\"count\":4,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1.5]"));
  // The clock: the hip rotation and the skin's displacer weights.
  CHECK(has(g.json, "\"name\":\"Clock\""));
  CHECK(count(g.json, "\"path\":\"weights\"") == 1);
  CHECK(count(g.json, "\"path\":\"rotation\"") == 2); // hip, knee
}

TEST_CASE("glb: an explicit endFrame zero exports only the first motion frame") {
  const Glb g = exportScene(std::string(kHumanoid) +
      "<HAnimMotion containerField='motions' joints='knee' channels='1 Xposition' "
      "values='4 10 20' endFrame='0' frameDuration='0.5'/>"
      "</HAnimHumanoid>");
  const auto doc = x3d::json::parseComplete(g.json);
  REQUIRE(g.report.animations == 1);
  const auto &samplers = doc->member("animations")->at(0).member("samplers")->array();
  REQUIRE(samplers.size() == 1);
  const auto positions = accessorRows(g, samplers.front().member("output")->number);
  REQUIRE(positions.size() == 2);
  CHECK(positions.at(0).at(0) == 4);
  CHECK(positions.at(1).at(0) == 4);
}

TEST_CASE("glb: descending motion starts at the authored startFrame") {
  const Glb g = exportScene(std::string(kHumanoid) +
      "<HAnimMotion containerField='motions' joints='knee' channels='1 Xposition' "
      "values='0 10 20' startFrame='2' endFrame='0' frameIncrement='-1' frameDuration='0.5'/>"
      "</HAnimHumanoid>");
  const auto doc = x3d::json::parseComplete(g.json);
  REQUIRE(g.report.animations == 1);
  const auto &samplers = doc->member("animations")->at(0).member("samplers")->array();
  REQUIRE(samplers.size() == 1);
  const auto positions = accessorRows(g, samplers.front().member("output")->number);
  REQUIRE(positions.size() == 4);
  CHECK(positions.at(0).at(0) == 20);
  CHECK(positions.at(1).at(0) == 10);
  CHECK(positions.at(2).at(0) == 0);
  CHECK(positions.at(3).at(0) == 0);
}

TEST_CASE("glb: a nonlooping motion with a large stride reaches the boundary pose") {
  const Glb g = exportScene(std::string(kHumanoid) +
      "<HAnimMotion containerField='motions' joints='knee' channels='1 Xposition' "
      "values='0 10 20' frameIndex='1' frameIncrement='2147483647' frameDuration='0.5'/>"
      "</HAnimHumanoid>");
  const auto doc = x3d::json::parseComplete(g.json);
  REQUIRE(g.report.animations == 1);
  const auto &samplers = doc->member("animations")->at(0).member("samplers")->array();
  REQUIRE(samplers.size() == 1);
  const auto positions = accessorRows(g, samplers.front().member("output")->number);
  REQUIRE(positions.size() == 3);
  CHECK(positions.at(0).at(0) == 10);
  CHECK(positions.at(1).at(0) == 20);
  CHECK(positions.at(2).at(0) == 20);
}

TEST_CASE("glb: Segment displacers become morph targets on the Segment's mesh") {
  const Glb g = exportScene(
      "<HAnimHumanoid name='H'><HAnimJoint DEF='j' containerField='skeleton' name='j'>"
      "<HAnimSegment DEF='seg' name='seg'>"
      "  <Coordinate DEF='P' containerField='coord' point='0 0 0 1 0 0 0 1 0'/>"
      "  <HAnimDisplacer DEF='d1' containerField='displacers' name='d1' coordIndex='2' "
      "    displacements='0 0 1' weight='0.25'/>"
      "  <HAnimDisplacer DEF='d2' containerField='displacers' name='d2' coordIndex='0' "
      "    displacements='1 0 0'/>"
      "  <Shape><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='P'/></IndexedFaceSet></Shape>"
      "  <Shape><Box/></Shape>"
      "</HAnimSegment></HAnimJoint></HAnimHumanoid>"
      "<TimeSensor DEF='Clock'/>"
      "<ScalarInterpolator DEF='W' key='0 1' keyValue='0 1'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='W' toField='set_fraction'/>"
      "<ROUTE fromNode='W' fromField='value_changed' toNode='d1' toField='weight'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(g.report.skippedAnimationChannels == 0);
  // Targets: no displacement, then each displacer at weight 1; the rest
  // weights reproduce the authored mesh.
  CHECK(has(g.json, "\"weights\":[0.75,0.25,0]"));
  CHECK(count(g.json, "\"path\":\"weights\"") == 1); // the Box is not displaced
  // Two keys x three weights.
  CHECK(has(g.json, "\"count\":6,\"type\":\"SCALAR\"}"));
}

TEST_CASE("glb: Site displacers (X3D 4.1) become morph targets on the Site's mesh") {
  const Glb g = exportScene(
      "<HAnimHumanoid name='H'><HAnimJoint DEF='j' containerField='skeleton' name='j'>"
      "<HAnimSite DEF='site' name='marker_pt'>"
      "  <Coordinate DEF='P' containerField='coord' point='0 0 0 1 0 0 0 1 0'/>"
      "  <HAnimDisplacer DEF='d1' containerField='displacers' name='d1' coordIndex='2' "
      "    displacements='0 0 1' weight='0.5'/>"
      "  <Shape><IndexedFaceSet coordIndex='0 1 2 -1'><Coordinate USE='P'/></IndexedFaceSet></Shape>"
      "</HAnimSite></HAnimJoint></HAnimHumanoid>"
      "<TimeSensor DEF='Clock'/>"
      "<ScalarInterpolator DEF='W' key='0 1' keyValue='0 1'/>"
      "<ROUTE fromNode='Clock' fromField='fraction_changed' toNode='W' toField='set_fraction'/>"
      "<ROUTE fromNode='W' fromField='value_changed' toNode='d1' toField='weight'/>");
  CHECK(g.report.skippedAnimationRoutes == 0);
  CHECK(has(g.json, "\"weights\":[0.5,0.5]"));
  CHECK(count(g.json, "\"path\":\"weights\"") == 1);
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
  CHECK(color[1][0] == doctest::Approx(0.5f + 0.2820948f));
}

TEST_CASE("glb: TextureProperties boundary modes govern the sampler wrap") {
  // §18.4.9: with a TextureProperties node the texture's repeatS/T are ignored.
  const Glb g = exportScene(
      "<Shape><Appearance><Material/>"
      "  <ImageTexture url='\"wood.png\"' repeatS='true' repeatT='false'>"
      "    <TextureProperties boundaryModeS='CLAMP_TO_EDGE' boundaryModeT='MIRRORED_REPEAT'/>"
      "  </ImageTexture>"
      "</Appearance><Box/></Shape>");
  CHECK(has(g.json, "\"samplers\":[{\"wrapS\":33071,\"wrapT\":33648}"));
}

TEST_CASE("glb: numbers are written with '.' whatever LC_NUMERIC is") {
  // snprintf follows LC_NUMERIC; a comma-decimal locale must not reach JSON.
  // Only the write runs under that locale (parsing is not under test here).
  const std::string text = "<X3D profile='Full' version='4.0'><Scene><Shape><Appearance>"
                           "<PhysicalMaterial metallic='0.25' roughness='0.5'/></Appearance><Box/>"
                           "</Shape></Scene></X3D>";
  sdk::X3DDocument doc = sdk::parseDocument(text, sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  sdk::SceneExtractor ex(ctx, doc.scene);
  const auto frame = ex.fullSnapshot();

  const char *previous = std::setlocale(LC_NUMERIC, nullptr);
  const std::string saved = previous ? previous : "C";
  const char *comma = nullptr;
  for (const char *name : {"de_DE.UTF-8", "de_DE.utf8", "fr_FR.UTF-8", "fr_FR.utf8", "de_DE"})
    if ((comma = std::setlocale(LC_NUMERIC, name))) break;
  if (!comma) MESSAGE("no comma-decimal locale installed; checking under the C locale");
  const std::string glb = sdk::writeGlb(ex, frame.added);
  std::setlocale(LC_NUMERIC, saved.c_str());

  REQUIRE(glb.size() >= 20);
  const std::string json = glb.substr(20, u32(glb, 12));
  CHECK(has(json, "\"metallicFactor\":0.25,\"roughnessFactor\":0.5"));
  CHECK(x3d::json::parse(json));
}

TEST_CASE("glb: malformed UTF-8 in a name becomes U+FFFD in the JSON chunk") {
  const Glb g = exportScene("<Transform DEF='Bad\xff" "Name' translation='1 0 0'>"
                            "<Shape><Box/></Shape></Transform>");
  CHECK_FALSE(has(g.json, "\xff"));
  CHECK(has(g.json, "Bad\xEF\xBF\xBDName"));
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
