// usd_stage_test.cpp — USD composition, the prims and values the stage step
// makes readable, and the material inputs X3D reads from one image.
#include "UsdSource.hpp"

#include "UsdTestScene.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <numbers>
#include <string>
#include <vector>

namespace imp = x3d::runtime::importer;
using namespace usdtest;

namespace {
imp::ImportScene load(TempScene &t, const std::string &body, const std::string &meta = "defaultPrim = \"R\"") {
  return imp::UsdSource{}.load(t.file("scene.usda", body, meta));
}

/// Nodes called `name`, or "name_<n>" for an instance.
std::vector<const imp::ImportNode *> named(const imp::ImportScene &s, const std::string &name) {
  std::vector<const imp::ImportNode *> out;
  for (const auto &n : s.nodes)
    if (n.name == name) out.push_back(&n);
  return out;
}

/// Meshes placed under visible nodes.
std::size_t placed(const imp::ImportScene &s) {
  std::size_t n = 0;
  std::vector<int> open = s.roots;
  while (!open.empty()) {
    const imp::ImportNode &node = s.nodes[static_cast<std::size_t>(open.back())];
    open.pop_back();
    if (!node.visible) continue;
    n += node.meshIndices.size();
    open.insert(open.end(), node.childIndices.begin(), node.childIndices.end());
  }
  return n;
}

double area(const imp::ImportMesh &m) {
  double sum = 0;
  for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
    const imp::Vec3 a = m.positions[m.indices[i]], b = m.positions[m.indices[i + 1]], c = m.positions[m.indices[i + 2]];
    const double ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z, vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
    sum += std::hypot(uy * vz - uz * vy, uz * vx - ux * vz, ux * vy - uy * vx) / 2;
  }
  return sum;
}

bool warned(const imp::ImportScene &s, const std::string &text) {
  return std::any_of(s.warnings.begin(), s.warnings.end(),
                     [&](const imp::ImportWarning &w) { return w.message.find(text) != std::string::npos; });
}

float x(const imp::ImportScene &s, const std::string &name) {
  const auto nodes = named(s, name);
  REQUIRE(nodes.size() == 1);
  return nodes[0]->localTransform.m[12];
}

std::string moved(float tx) {
  return "double3 xformOp:translate = (" + std::to_string(tx) +
         ", 0, 0)\nuniform token[] xformOpOrder = [\"xformOp:translate\"]\n";
}
const std::string kMesh = "def Mesh \"M\" {\n" + kTriangle + "}\n";
} // namespace

TEST_CASE("usd composition: a stronger layer wins, and a class is inherited") {
  TempScene t;
  t.file("weak.usda", "def Xform \"R\" { def Xform \"A\" {\n" + moved(1) + "}\ndef Xform \"B\" {\n" + moved(2) + "} }");
  const auto s = load(t, "over \"R\" { over \"A\" { double3 xformOp:translate = (5, 0, 0) } }", "subLayers = [@./weak.usda@]");
  CHECK(x(s, "A") == 5);
  CHECK(x(s, "B") == 2);

  const auto i = load(t, "class \"C\" {\n" + moved(3) + kMesh + "}\ndef Xform \"R\" { def Xform \"A\" (inherits = </C>) {} }");
  CHECK(x(i, "A") == 3);
  CHECK(placed(i) == 1);
}

TEST_CASE("usd composition: a variant inside a variant, and only the selected one") {
  TempScene t;
  const auto s = load(t, "def Xform \"R\" (variants = { string a = \"one\" }\nprepend variantSets = \"a\") {\n"
                         "variantSet \"a\" = {\n\"one\" (variants = { string b = \"in\" }\nprepend variantSets = \"b\") {\n"
                         "variantSet \"b\" = { \"in\" { def Xform \"In\" {} }\n\"out\" { def Xform \"Out\" {} } }\n}\n"
                         "\"two\" { def Xform \"Two\" {} }\n} }");
  CHECK(named(s, "In").size() == 1);
  CHECK(named(s, "Out").empty());
  CHECK(named(s, "Two").empty());
}

TEST_CASE("usd composition: a missing reference leaves the rest and is reported") {
  TempScene t;
  const auto s = load(t, "def Xform \"R\" { def Xform \"A\" (references = @./gone.usda@) {}\n" + kMesh + "}");
  CHECK(placed(s) == 1);
  CHECK(warned(s, "gone.usda"));
}

TEST_CASE("usd composition: a reference's time offset moves its samples") {
  TempScene t;
  t.file("anim.usda", "def Xform \"R\" { def Xform \"A\" {\ndouble3 xformOp:translate.timeSamples = { 0: (0, 0, 0), 24: (1, 0, 0) }\n"
                      "uniform token[] xformOpOrder = [\"xformOp:translate\"]\n} }");
  const auto s = load(t, "def Xform \"R\" (references = @./anim.usda@ (offset = 48; scale = 2)) {}",
                      "timeCodesPerSecond = 24\nstartTimeCode = 0");
  REQUIRE(s.animations.size() == 1);
  const auto &times = s.animations[0].channels.at(0).times;
  REQUIRE(times.size() == 2);
  CHECK(times[1] - times[0] == doctest::Approx(2.0f));
}

TEST_CASE("usd composition: layers edit one list of relationship targets") {
  TempScene t;
  const std::string sphere = "{ double radius = 1 }\n";
  t.file("weak.usda", "def Xform \"R\" { def PointInstancer \"P\" {\nprepend rel prototypes = [</R/P/A>]\n"
                      "int[] protoIndices = [0, 1]\npoint3f[] positions = [(0,0,0),(5,0,0)]\ndef Sphere \"A\" " + sphere + "} }");
  const auto s = load(t, "over \"R\" { over \"P\" {\nprepend rel prototypes = [</R/P/B>]\ndef Cube \"B\" { double size = 1 }\n} }",
                      "subLayers = [@./weak.usda@]");
  CHECK(named(s, "A").size() == 1);
  CHECK(named(s, "B").size() == 1);
}

TEST_CASE("usd: instances share meshes and are all placed") {
  TempScene t;
  t.file("part.usda", "def Xform \"R\" { def Xform \"Inner\" {\n" + kMesh + "} }");
  std::string body = "def Xform \"R\" {\n";
  for (int i = 0; i < 20; ++i)
    body += "def Xform \"I" + std::to_string(i) + "\" (instanceable = true\nreferences = @./part.usda@) {\n" + moved(float(i)) + "}\n";
  const auto s = load(t, body + "}");
  CHECK(s.meshes.size() == 1);
  CHECK(placed(s) == 20);
  CHECK(x(s, "I7") == 7);
}

TEST_CASE("usd: prims a renderer does not draw are left out") {
  TempScene t;
  const auto s = load(t, "over \"Only\" {\n" + kMesh + "}\nclass \"C\" {\n" + kMesh + "}\ndef Xform \"R\" {\n" + kMesh +
                             "def Mesh \"G\" {\nuniform token purpose = \"guide\"\n" + kTriangle +
                             "}\ndef Mesh \"H\" {\ntoken visibility = \"invisible\"\n" + kTriangle + "} }");
  CHECK(placed(s) == 1);
  CHECK(warned(s, "guide"));
}

TEST_CASE("usd: animated visibility becomes a stepped channel") {
  TempScene t;
  const auto s = load(t, "def Xform \"R\" {\ntoken visibility.timeSamples = { 0: \"inherited\", 24: \"invisible\" }\n" + kMesh + "}");
  REQUIRE(s.animations.size() == 1);
  REQUIRE(s.animations[0].channels.size() == 1);
  CHECK(s.animations[0].channels[0].path == imp::AnimationChannel::Path::Visibility);
  CHECK(s.animations[0].channels[0].values == std::vector<float>{1, 0});
}

TEST_CASE("usd: implicit shapes have the size USD gives them") {
  TempScene t;
  const auto shape = [&](const std::string &type, const std::string &attributes) {
    const auto s = load(t, "def " + type + " \"R\" {\n" + attributes + "\n}");
    REQUIRE(s.meshes.size() == 1);
    return area(s.meshes[0]);
  };
  const double pi = 3.14159265;
  CHECK(shape("Cube", "double size = 3") == doctest::Approx(54));
  CHECK(shape("Cube", "") == doctest::Approx(24));
  CHECK(shape("Sphere", "double radius = 2") == doctest::Approx(16 * pi).epsilon(0.02));
  CHECK(shape("Cylinder", "double radius = 1\ndouble height = 3\nuniform token axis = \"X\"") == doctest::Approx(8 * pi).epsilon(0.02));
  CHECK(shape("Cone", "double radius = 3\ndouble height = 4") == doctest::Approx(24 * pi).epsilon(0.02));
  CHECK(shape("Capsule", "double radius = 1\ndouble height = 2") == doctest::Approx(8 * pi).epsilon(0.02));
}

TEST_CASE("usd: points and curves keep their topology and colour") {
  TempScene t;
  const auto s = load(t, "def Xform \"R\" {\ndef Points \"P\" {\npoint3f[] points = [(0,0,0),(1,0,0)]\n"
                         "color3f[] primvars:displayColor = [(1,0,0)]\n}\n"
                         "def BasisCurves \"C\" {\nuniform token type = \"linear\"\nint[] curveVertexCounts = [2, 3]\n"
                         "point3f[] points = [(0,0,0),(1,0,0),(0,1,0),(1,1,0),(2,1,0)]\n} }");
  REQUIRE(s.meshes.size() == 2);
  CHECK(s.meshes[0].topology == imp::ImportMesh::Topology::Points);
  CHECK(s.materials[static_cast<std::size_t>(s.meshes[0].materialIndex)].diffuse.y == 0);
  CHECK(s.meshes[1].topology == imp::ImportMesh::Topology::Lines);
  CHECK(s.meshes[1].indices.size() == 6);
}

TEST_CASE("usd: polygons of any size are filled, concave ones too") {
  TempScene t;
  const auto s = load(t, "def Mesh \"R\" {\npoint3f[] points = [(0,0,0),(4,0,0),(4,4,0),(2,1,0),(0,4,0)]\n"
                         "int[] faceVertexCounts = [5]\nint[] faceVertexIndices = [0,1,2,3,4]\n}");
  REQUIRE(s.meshes.size() == 1);
  CHECK(area(s.meshes[0]) == doctest::Approx(10));
}

TEST_CASE("usd: a mesh or material that cannot be read does not take the file with it") {
  TempScene t;
  const auto s = load(t, "def Xform \"R\" {\n" + kMesh +
                             "def Mesh \"Bad\" {\npoint3f[] points = [(0,0,0)]\nint[] faceVertexCounts = [3]\n"
                             "int[] faceVertexIndices = [0,1,2]\n}\ndef Mesh \"Typed\" {\nint[] points = [1, 2]\n}\n"
                             "def Mesh \"Bound\" {\n" + kTriangle + "rel material:binding = </R/Mat>\n}\n"
                             "def Material \"Mat\" { token outputs:surface.connect = </R/Mat/None.outputs:surface> } }");
  CHECK(placed(s) == 2);
  CHECK(warned(s, "/R/Typed"));
}

TEST_CASE("usd: double and half arrays read like float ones") {
  TempScene t;
  const auto s = load(t, "def Mesh \"R\" {\npoint3d[] points = [(0,0,0),(1,0,0),(0,1,0)]\nnormal3h[] normals = [(0,0,1),(0,0,1),(0,0,1)]\n"
                         "int[] faceVertexCounts = [3]\nint[] faceVertexIndices = [0,1,2]\n"
                         "texCoord2d[] primvars:st = [(0,0),(1,0),(0,1)] (interpolation = \"vertex\")\ntexCoord3h[] primvars:uvw = [(0,0,0)]\n}");
  REQUIRE(s.meshes.size() == 1);
  CHECK(area(s.meshes[0]) == doctest::Approx(0.5));
  CHECK(s.meshes[0].normals.size() == s.meshes[0].positions.size());
}

TEST_CASE("usd: a polygonal mesh without normals is faceted, a subdivision surface smooth") {
  TempScene t;
  const auto flat = [&](const std::string &scheme) {
    return load(t, "def Mesh \"R\" {\nuniform token subdivisionScheme = \"" + scheme + "\"\n" + kTriangle + "}").meshes.at(0).flatNormals;
  };
  CHECK(flat("none"));
  CHECK_FALSE(flat("catmullClark"));
}

TEST_CASE("usd: time samples count when an attribute has a default value too") {
  TempScene t;
  const auto s = load(t, "def Xform \"R\" {\ndouble3 xformOp:translate = (9, 9, 9)\n"
                         "double3 xformOp:translate.timeSamples = { 0: (1, 0, 0), 24: (2, 0, 0) }\n"
                         "uniform token[] xformOpOrder = [\"xformOp:translate\"]\n}");
  REQUIRE(s.animations.size() == 1);
  const auto &c = s.animations[0].channels.at(0);
  REQUIRE(c.path == imp::AnimationChannel::Path::Translation);
  CHECK(c.values == std::vector<float>{1, 0, 0, 2, 0, 0});
  const auto r = named(s, "R");
  REQUIRE(r.size() == 1);
  REQUIRE(r[0]->trs);
  CHECK(r[0]->trs->translation.x == 1);
}

namespace {
/// A material whose surface has `inputs`; textures A, B and C read their own
/// files with `st`.
std::string textured(const std::string &inputs, const std::string &texture = "") {
  std::string body = "def Xform \"R\" {\ndef Mesh \"M\" {\n" + kTriangle +
                     "rel material:binding = </R/Mat>\ntexCoord2f[] primvars:st = [(0,0),(1,0),(0,1)] (interpolation = \"vertex\")\n}\n"
                     "def Material \"Mat\" {\ntoken outputs:surface.connect = </R/Mat/S.outputs:surface>\n"
                     "def Shader \"S\" {\nuniform token info:id = \"UsdPreviewSurface\"\ntoken outputs:surface\n" + inputs + "}\n"
                     "def Shader \"P\" {\nuniform token info:id = \"UsdPrimvarReader_float2\"\nstring inputs:varname = \"st\"\nfloat2 outputs:result\n}\n";
  for (const char *n : {"A", "B", "C"})
    body += std::string("def Shader \"") + n + "\" {\nuniform token info:id = \"UsdUVTexture\"\nasset inputs:file = @./" + n +
            ".png@\nfloat2 inputs:st.connect = </R/Mat/P.outputs:result>\nfloat3 outputs:rgb\nfloat outputs:r\nfloat outputs:g\n"
            "float outputs:b\nfloat outputs:a\n" + texture + "}\n";
  return body + "} }";
}
std::string connected(const std::string &type, const std::string &input, const std::string &output) {
  return type + " inputs:" + input + ".connect = </R/Mat/" + output + ">\n";
}
} // namespace

TEST_CASE("usd: separate roughness, metallic and opacity images are packed for X3D") {
  TempScene t;
  for (const char *n : {"A", "B", "C"}) t.file(std::string(n) + ".png", n);
  const auto s = load(t, textured(connected("color3f", "diffuseColor", "A.outputs:rgb") + connected("float", "opacity", "B.outputs:r") +
                                  connected("float", "roughness", "B.outputs:r") + connected("float", "metallic", "C.outputs:r")));
  REQUIRE(!s.materials.empty());
  const imp::ImportMaterial &m = s.materials[0];
  REQUIRE(m.textures.baseColor);
  REQUIRE(m.textures.baseColor->packedIndex);
  REQUIRE(m.textures.metallicRoughness);
  REQUIRE(m.textures.metallicRoughness->packedIndex);
  REQUIRE(s.embedded.size() == 3);
  const auto &colour = s.packed[static_cast<std::size_t>(*m.textures.baseColor->packedIndex)];
  CHECK(sameImage(*colour.channels[0].image, *colour.fallback));
  CHECK(colour.channels[2].channel == 2);
  const auto &mr = s.packed[static_cast<std::size_t>(*m.textures.metallicRoughness->packedIndex)];
  CHECK(sameImage(*mr.channels[1].image, *colour.channels[3].image)); // both read B
  CHECK_FALSE(sameImage(*mr.channels[1].image, *mr.channels[2].image));
  CHECK(m.alpha == imp::AlphaMode::Blend);
  CHECK(m.pbr->roughness == 1);
  CHECK(m.pbr->metallic == 1);
}

TEST_CASE("usd: images already laid out as X3D reads them are not packed") {
  TempScene t;
  for (const char *n : {"A", "B", "C"}) t.file(std::string(n) + ".png", n);
  const auto s = load(t, textured(connected("color3f", "diffuseColor", "A.outputs:rgb") + connected("float", "opacity", "A.outputs:a") +
                                  connected("float", "roughness", "B.outputs:g") + connected("float", "metallic", "B.outputs:b")));
  CHECK(s.packed.empty());
  CHECK(s.materials.at(0).textures.metallicRoughness.has_value());
}

TEST_CASE("usd: a texture without coordinates colours the surface with its texel at (0, 0)") {
  TempScene t;
  t.file("A.png", "A");
  const auto s = load(t, "def Xform \"R\" {\n def Mesh \"m\" (prepend apiSchemas = [\"MaterialBindingAPI\"]) {\n" + kTriangle +
                             "texCoord2f[] primvars:map1 = [(0,0),(1,0),(0,1)] (interpolation = \"vertex\")\n"
                             "rel material:binding = </R/M>\n }\n def Material \"M\" {\n"
                             "token outputs:surface.connect = </R/M/S.outputs:surface>\n"
                             "def Shader \"S\" { uniform token info:id = \"UsdPreviewSurface\"\n"
                             "color3f inputs:diffuseColor.connect = </R/M/A.outputs:rgb>\n token outputs:surface }\n"
                             "def Shader \"A\" { uniform token info:id = \"UsdUVTexture\"\n"
                             "asset inputs:file = @A.png@\n float3 outputs:rgb }\n }\n}");
  REQUIRE(s.meshes.size() == 1);
  REQUIRE(s.meshes[0].uvSets.size() == 1);
  REQUIRE(s.meshes[0].uvSets[0].size() == 3);
  for (const auto &uv : s.meshes[0].uvSets[0]) CHECK((uv.x == 0 && uv.y == 0));
}

TEST_CASE("usd: texture scale and bias reach the packed channel or the colour factor") {
  TempScene t;
  for (const char *n : {"A", "B", "C"}) t.file(std::string(n) + ".png", n);
  const auto s = load(t, textured(connected("color3f", "diffuseColor", "A.outputs:rgb") + connected("float", "roughness", "B.outputs:g"),
                                  "float4 inputs:scale = (0.5, 0.25, 1, 1)\n"));
  const imp::ImportMaterial &m = s.materials.at(0);
  CHECK(m.pbr->baseColor.x == 0.5f);
  CHECK(m.pbr->baseColor.y == 0.25f);
  REQUIRE(s.packed.size() == 1);
  CHECK(s.packed[0].channels[1].scale == 0.25f);
}

TEST_CASE("usd: a connected input reads its connection, whatever value stands beside it") {
  TempScene t;
  for (const char *n : {"A", "B", "C"}) t.file(std::string(n) + ".png", n);
  const auto s = load(t, textured("color3f inputs:diffuseColor = (0.5, 0.7, 0.3)\n" + connected("color3f", "diffuseColor", "A.outputs:rgb") +
                                  "float inputs:roughness = 0.3\n" + connected("float", "roughness", "B.outputs:g")));
  const imp::ImportMaterial &m = s.materials.at(0);
  CHECK(m.textures.baseColor.has_value());
  CHECK(m.textures.metallicRoughness.has_value());
  REQUIRE(m.pbr);
  CHECK(m.pbr->baseColor.x == 1);
  CHECK(m.pbr->roughness == 1);
}

TEST_CASE("usd: generated normals do not depend on the size of the mesh") {
  for (const char *size : {"1", "0.001", "0.000001", "100000"}) {
    CAPTURE(size);
    TempScene t;
    const std::string k = size;
    // A subdivision surface in the plane x = 0, front face towards +X.
    const auto s = load(t, "def Xform \"R\" { def Mesh \"M\" {\npoint3f[] points=[(0,0,0),(0," + k + ",0),(0," + k + "," + k +
                               "),(0,0," + k + ")]\nint[] faceVertexCounts=[4]\nint[] faceVertexIndices=[0,1,2,3]\n} }");
    REQUIRE(s.meshes.size() == 1);
    REQUIRE(s.meshes[0].normals.size() == s.meshes[0].positions.size());
    for (const auto &n : s.meshes[0].normals) {
      CHECK(n.x == doctest::Approx(1));
      CHECK(n.y == doctest::Approx(0));
      CHECK(n.z == doctest::Approx(0));
    }
  }
}

TEST_CASE("usd: a leftHanded mesh is wound the other way") {
  for (const bool faceted : {true, false}) {
    CAPTURE(faceted);
    TempScene t;
    const auto s = load(t, std::string("def Xform \"R\" { def Mesh \"M\" {\npoint3f[] points=[(0,0,0),(1,0,0),(1,1,0),(0,1,0)]\n") +
                               "int[] faceVertexCounts=[4]\nint[] faceVertexIndices=[0,3,2,1]\nuniform token orientation=\"leftHanded\"\n" +
                               (faceted ? "uniform token subdivisionScheme=\"none\"\n" : "") + "} }");
    REQUIRE(s.meshes.size() == 1);
    const imp::ImportMesh &m = s.meshes[0];
    REQUIRE(m.indices.size() == 6);
    for (std::size_t i = 0; i < m.indices.size(); i += 3) {
      const auto a = m.positions[m.indices[i]], b = m.positions[m.indices[i + 1]], c = m.positions[m.indices[i + 2]];
      CHECK((b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > 0); // counter-clockwise seen from +Z
    }
    CHECK(m.normals.empty() == faceted);
    for (const auto &n : m.normals) CHECK(n.z == doctest::Approx(1));
  }
}

TEST_CASE("usd: a turn of more than half a circle between two keys keeps its direction and length") {
  for (const float degrees : {270.0f, 360.0f, -720.0f}) {
    CAPTURE(degrees);
    TempScene t;
    const auto s = load(t, "def Xform \"R\" {\ndouble xformOp:rotateZ.timeSamples = { 0: 0, 24: " + std::to_string(degrees) +
                               " }\nuniform token[] xformOpOrder = [\"xformOp:rotateZ\"]\n" + kMesh + "}");
    REQUIRE(s.animations.size() == 1);
    const auto &channels = s.animations[0].channels;
    const auto c = std::find_if(channels.begin(), channels.end(), [](const auto &ch) {
      return ch.path == imp::AnimationChannel::Path::Rotation;
    });
    REQUIRE(c != channels.end());
    REQUIRE(c->values.size() == c->times.size() * 4);
    double turned = 0;
    for (std::size_t k = 1; k < c->times.size(); ++k) {
      const float *p = &c->values[(k - 1) * 4], *q = &c->values[k * 4];
      // The z angle of conj(p) * q, on the shorter arc.
      double half = std::atan2(p[3] * q[2] - p[2] * q[3], p[3] * q[3] + p[2] * q[2]);
      if (half > std::numbers::pi / 2) half -= std::numbers::pi;
      if (half < -std::numbers::pi / 2) half += std::numbers::pi;
      turned += 2 * half * 180 / std::numbers::pi;
    }
    CHECK(turned == doctest::Approx(degrees).epsilon(1e-3));
  }
}

TEST_CASE("usd composition: the variants left out are named") {
  TempScene t;
  const auto s = load(t, "def Xform \"R\" (variants = { string look = \"red\" }\nprepend variantSets = \"look\") {\n" + kMesh +
                         "variantSet \"look\" = {\n\"red\" { }\n\"blue\" { }\n\"green\" { }\n}\n}");
  CHECK(warned(s, "variant set 'look'"));
  CHECK(warned(s, "'blue'"));
  CHECK(warned(s, "'green'"));
}

TEST_CASE("usd: keys added for turns are bounded over the whole model") {
  TempScene t;
  std::string body = "def Xform \"R\" {\n";
  for (int i = 0; i < 20; ++i)
    body += "def Xform \"a" + std::to_string(i) + "\" {\ndouble xformOp:rotateZ.timeSamples = { 0: 0, 24: 900000 }\n"
            "uniform token[] xformOpOrder = [\"xformOp:rotateZ\"]\n}\n";
  const auto s = load(t, body + "}");
  std::size_t keys = 0;
  for (const auto &a : s.animations)
    for (const auto &c : a.channels)
      if (c.path == imp::AnimationChannel::Path::Rotation) keys += c.times.size();
  CHECK(keys > 40);
  CHECK(keys <= 40 + 65536);
  CHECK(warned(s, "turns too often"));
}

TEST_CASE("usd: an input X3D has no texture for keeps its value, and other renderers' shaders are not mentioned") {
  TempScene t;
  t.file("A.png", "A");
  std::string body = textured("float inputs:clearcoat = 0.7\n" + connected("float", "clearcoat", "A.outputs:r") +
                              "float inputs:opacityThreshold = 0.5\n" + connected("float", "opacityThreshold", "A.outputs:r") +
                              connected("float", "ior", "A.outputs:r"));
  body.insert(body.rfind("} }"), "def Shader \"Other\" {\nuniform token info:id = \"ND_standard_surface_surfaceshader\"\n"
                                 "float inputs:base = 0.5\nfloat inputs:base.connect = </R/Mat/A.outputs:r>\n}\n");
  const auto s = load(t, body);
  const imp::ImportMaterial &m = s.materials.at(0);
  CHECK(m.clearcoat == doctest::Approx(0.7f));
  CHECK(m.alpha == imp::AlphaMode::Mask);
  CHECK(m.alphaCutoff == 0.5f);
  CHECK(m.ior == 1.5f);
  for (const char *input : {"clearcoat", "opacityThreshold", "ior"})
    CHECK(warned(s, std::string("X3D has no texture for inputs:") + input));
  CHECK_FALSE(warned(s, "Other"));
}

TEST_CASE("usd: missing textures are named") {
  TempScene t;
  const auto s = load(t, textured(connected("float", "roughness", "A.outputs:g") + connected("float", "metallic", "B.outputs:b")));
  CHECK(warned(s, "texture 'A.png' is missing"));
  CHECK(warned(s, "texture 'B.png' is missing"));
}

TEST_CASE("usd: camera clipping distances and orthographic size are in metres") {
  TempScene t;
  const auto s = load(t, "def Camera \"C\" {\nfloat2 clippingRange = (10, 4000)\ntoken projection = \"orthographic\"\n"
                         "float horizontalAperture = 2000\nfloat verticalAperture = 1000\n}",
                      "metersPerUnit = 0.01");
  REQUIRE(s.cameras.size() == 1);
  CHECK(s.cameras[0].znear == doctest::Approx(0.1f));
  CHECK(s.cameras[0].zfar == doctest::Approx(40));
  CHECK(s.cameras[0].xmag == doctest::Approx(1));
}
