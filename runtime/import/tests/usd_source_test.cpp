// usd_source_test.cpp — the USD backend on committed USDA fixtures and on the
// pinned tinyusdz checkout's USDZ model.
#include "UsdSource.hpp"

#include "AssetImport.hpp"
#include "EnvironmentLight.hpp"
#include "ImportEmit.hpp"
#include "UsdTestScene.hpp"
#include "x3d/nodes/EnvironmentLight.hpp"
#include "x3d/sdk.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace imp = x3d::runtime::importer;
namespace sdk = x3d::sdk;
using namespace usdtest;

namespace {
std::string fixture(const std::string &name) { return std::string(X3D_IMPORT_FIXTURES) + "/usd/" + name; }
const imp::ImportNode *named(const imp::ImportScene &s, const std::string &n) {
  for (const auto &node : s.nodes)
    if (node.name == n) return &node;
  return nullptr;
}

} // namespace

TEST_CASE("usd: registered for .usd, .usda, .usdc and .usdz") {
  imp::BackendRegistry r = imp::builtinBackends();
  imp::addUsdBackend(r);
  for (const char *p : {"a.usd", "a.usda", "a.USDC", "a.usdz"}) {
    REQUIRE(r.select(p) != nullptr);
    CHECK(r.select(p)->name == "usd");
  }
}

TEST_CASE("usd: composed references and sublayers resolve geometry") {
  const imp::ImportScene s = imp::UsdSource{}.load(fixture("composed/root.usda"));
  REQUIRE(s.meshes.size() == 2);
  for (const auto &m : s.meshes) {
    CHECK(m.positions.size() == 3);
    CHECK(m.indices.size() == 3);
  }
}

TEST_CASE("usd: UsdPreviewSurface values X3D cannot hold are kept for materialGlsl") {
  const imp::ImportScene s = imp::UsdSource{}.load(fixture("material_params.usda"));
  REQUIRE(!s.materials.empty());
  const imp::ImportMaterial &m = s.materials[0];
  CHECK(m.useSpecularWorkflow);
  CHECK(m.ior == doctest::Approx(1.4f).epsilon(1e-3));
  CHECK(m.clearcoat == doctest::Approx(0.7f).epsilon(1e-3));
  CHECK(m.clearcoatRoughness == doctest::Approx(0.2f).epsilon(1e-3));
  CHECK(m.opacity == doctest::Approx(0.5f).epsilon(1e-3));
  CHECK(m.specular.x == doctest::Approx(0.9f).epsilon(1e-3));
  CHECK(m.alpha == imp::AlphaMode::Mask);
  CHECK(m.alphaCutoff == doctest::Approx(0.3f).epsilon(1e-3));
}

TEST_CASE("usd: stage frame, camera, lights, xform animation, subsets, displayColor") {
  const imp::ImportScene s = imp::UsdSource{}.load(fixture("stage.usda"));
  // Z-up centimetres: one root that rotates -90 degrees about X and scales 0.01.
  REQUIRE(s.roots.size() == 1);
  const imp::ImportNode &root = s.nodes[static_cast<std::size_t>(s.roots[0])];
  CHECK(root.name == "stage");
  CHECK(root.localTransform.m[0] == doctest::Approx(0.01f));
  CHECK(root.localTransform.m[6] == doctest::Approx(-0.01f));
  CHECK(root.localTransform.m[9] == doctest::Approx(0.01f));

  REQUIRE(s.cameras.size() == 1);
  CHECK(s.cameras[0].yfov == doctest::Approx(2 * std::atan(12.0f / 50.0f)).epsilon(1e-4));
  CHECK(s.cameras[0].aspectRatio == doctest::Approx(1.5f));
  CHECK(s.cameras[0].znear == doctest::Approx(0.005f));
  CHECK(s.cameras[0].zfar == doctest::Approx(5.0f));
  REQUIRE(named(s, "Cam"));
  CHECK(named(s, "Cam")->camera == 0);

  REQUIRE(s.lights.size() == 2);
  const imp::ImportLight *sun = nullptr, *lamp = nullptr;
  for (const auto &l : s.lights) (l.name == "Sun" ? sun : lamp) = &l;
  REQUIRE(sun);
  REQUIRE(lamp);
  CHECK(sun->kind == imp::ImportLight::Kind::Directional);
  CHECK(sun->intensity == doctest::Approx(0.75f)); // 0.375 * 2^1
  CHECK(sun->color.y == doctest::Approx(0.5f));
  CHECK(lamp->kind == imp::ImportLight::Kind::Spot);
  CHECK(lamp->outerConeAngle == doctest::Approx(30.0f * 3.14159265f / 180.0f).epsilon(1e-4));
  CHECK(lamp->innerConeAngle == doctest::Approx(15.0f * 3.14159265f / 180.0f).epsilon(1e-4));

  REQUIRE(s.animations.size() == 1);
  const auto &ch = s.animations[0].channels;
  REQUIRE(ch.size() == 3);
  CHECK(ch[0].path == imp::AnimationChannel::Path::Translation);
  REQUIRE(ch[0].times.size() == 3);
  CHECK(ch[0].times[1] == doctest::Approx(1.0f)); // timecode 24 at 24 per second
  CHECK(ch[0].values[3] == doctest::Approx(100.0f));

  // The quad splits into its two materialBind subsets.
  const imp::ImportNode *quad = named(s, "Quad");
  REQUIRE(quad);
  REQUIRE(quad->meshIndices.size() == 2);
  for (int mi : quad->meshIndices) CHECK(s.meshes[static_cast<std::size_t>(mi)].indices.size() == 3);
  const auto &m0 = s.materials[static_cast<std::size_t>(s.meshes[static_cast<std::size_t>(quad->meshIndices[0])].materialIndex)];
  const auto &m1 = s.materials[static_cast<std::size_t>(s.meshes[static_cast<std::size_t>(quad->meshIndices[1])].materialIndex)];
  CHECK(m0.name != m1.name);

  // An unbound mesh gets its displayColor; doubleSided reaches the material.
  const imp::ImportNode *plain = named(s, "Plain");
  REQUIRE(plain);
  REQUIRE(plain->meshIndices.size() == 1);
  const auto &pm = s.materials[static_cast<std::size_t>(s.meshes[static_cast<std::size_t>(plain->meshIndices[0])].materialIndex)];
  CHECK(pm.diffuse.y == doctest::Approx(0.9f));
  CHECK(pm.doubleSided);
}

TEST_CASE("usd: a skeleton, its SkelAnimation and a blend shape") {
  const imp::ImportScene s = imp::UsdSource{}.load(fixture("skel.usda"));
  REQUIRE(s.skins.size() == 1);
  CHECK(s.skins[0].joints.size() == 2);
  const imp::ImportNode *leg = named(s, "Leg");
  REQUIRE(leg);
  CHECK(leg->skin == 0);
  REQUIRE(leg->meshIndices.size() == 1);
  const imp::ImportMesh &m = s.meshes[static_cast<std::size_t>(leg->meshIndices[0])];
  CHECK(m.influences.size() == m.positions.size());
  REQUIRE(m.morphTargets.size() == 1);
  REQUIRE(s.animations.size() == 1);
  bool rotation = false, weights = false;
  for (const auto &c : s.animations[0].channels) {
    rotation = rotation || c.path == imp::AnimationChannel::Path::Rotation;
    weights = weights || c.path == imp::AnimationChannel::Path::Weights;
  }
  CHECK(rotation);
  CHECK(weights);

  // The emitted document runs and skins the mesh.
  imp::ImportOptions o;
  o.textures = false;
  const imp::ImportResult r = imp::importScene(s, "", o);
  CHECK(r.report.emit.humanoids == 1);
  const std::string xml = sdk::XmlWriter{}.writeDocument(r.document);
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  CHECK(session->routes().rejected.empty());
}

TEST_CASE("usd: a USDZ archive keeps its texture's original bytes") {
  const imp::ImportScene s = imp::UsdSource{}.load(std::string(X3D_TINYUSDZ_MODELS) + "/texture-cat-plane.usdz");
  REQUIRE(s.embedded.size() >= 1);
  const imp::EmbeddedTexture &e = s.embedded[0];
  CHECK(e.hintExt == "jpg");
  REQUIRE(e.bytes.size() >= 3);
  CHECK(e.bytes[0] == 0xFF);
  CHECK(e.bytes[1] == 0xD8);
  CHECK(e.width == 0);
}

TEST_CASE("usd: a transformed texture on a uv set the mesh lacks reads one texel") {
  // The material reads st1 through a UsdTransform2d; the mesh has no uv sets.
  // Baking read uvSets[1] of a one-element vector.
  const imp::ImportScene s = imp::UsdSource{}.load(fixture("uv_set_missing.usda"));
  REQUIRE(s.materials.size() == 1);
  REQUIRE(s.materials[0].textures.baseColor);
  REQUIRE(s.meshes.size() == 1);
  for (const auto &set : s.meshes[0].uvSets) {
    REQUIRE(set.size() == s.meshes[0].positions.size());
    for (const auto &uv : set) CHECK((uv.x == set[0].x && uv.y == set[0].y));
  }
}

TEST_CASE("usd: several references on one prim all compose") {
  // Composing the first one freed the list being read.
  TempScene t;
  const auto s = imp::UsdSource{}.load(
      t.file("multi.usda", "class Xform \"A\" { def Mesh \"Ma\" {\n" + kTriangle + "} }\nclass Xform \"B\" { def Mesh \"Mb\" {\n" +
                               kTriangle + "} }\ndef Xform \"R\" (references = [</A>, </B>]) {}"));
  int found = 0;
  for (const auto &n : s.nodes) found += n.name == "Ma" || n.name == "Mb";
  CHECK(found >= 2);
}

TEST_CASE("usd: arcs that repeat or contain themselves are refused, not followed forever") {
  TempScene t;
  std::string doubling = "def Xform \"R\" (references = </P0>) {}\n";
  for (int i = 0; i < 40; ++i) {
    const std::string next = "(references = </P" + std::to_string(i + 1) + ">) {}\n";
    doubling += "def Xform \"P" + std::to_string(i) + "\" { def Xform \"a\" " + next + "def Xform \"b\" " + next + "}\n";
  }
  CHECK_THROWS(imp::UsdSource{}.load(t.file("doubling.usda", doubling + "def Xform \"P40\" {}")));
  // Each pass read a cached pointer into the layer of the pass before.
  CHECK_THROWS(imp::UsdSource{}.load(
      t.file("inherits.usda", "def Xform \"R\" { def Xform \"a\" (inherits = </R>) {}\ndef Xform \"b\" (inherits = </R>) {} }")));
  CHECK_NOTHROW(imp::UsdSource{}.load(t.file("sub.usda", "def Xform \"R\" {}", "subLayers = [@./sub.usda@, @./sub.usda@]")));
}

TEST_CASE("usd: every kind of copied content counts towards the composition limit") {
  TempScene t;
  const auto referenced = [](const std::string &def, int times) {
    std::string body = def + "def Xform \"R\" {\n";
    for (int i = 0; i < times; ++i) body += "def Xform \"c" + std::to_string(i) + "\" (references = </P>) {}\n";
    return body + "}\n";
  };
  const auto prim = [](const std::string &meta, const std::string &body) {
    return "def Xform \"P\" (" + meta + ") {\n" + body + "}\n";
  };
  const std::string text(4 << 20, 'x');
  // Each copy takes megabytes that a count of prims and array elements misses.
  const std::string defs[] = {
      prim("", "rel r = [" + repeated("</P>,", 20000) + "</P>]\n"),
      prim("", "custom string s = \"a\"\ncustom string[] t = [\"" + text + "\"]\n"),
      prim("customData = { string s = \"" + text + "\" }", ""),
      prim("variants = { string v = \"a\" }\nvariantSets = \"v\"", "variantSet \"v\" = { \"a\" { custom string s = \"" + text + "\"\n} }\n"),
  };
  for (const auto &def : defs)
    CHECK_THROWS_WITH(imp::UsdSource{}.load(t.file("copies.usda", referenced(def, 400))),
                      doctest::Contains("Composition grows too large"));
  for (const auto &def : defs) CHECK_NOTHROW(imp::UsdSource{}.load(t.file("copies.usda", referenced(def, 2))));
}

TEST_CASE("usd: a long animation composes") {
  // Each key counted as a whole property, so a file this size was refused.
  TempScene t;
  std::string keys;
  for (int i = 0; i < 2000; ++i) keys += std::to_string(i) + ": (" + std::to_string(i) + ", 0, 0),";
  std::string body = "def Xform \"P0\" {\n";
  for (int i = 0; i < 50; ++i)
    body += "def Xform \"j" + std::to_string(i) + "\" {\ndouble3 xformOp:translate.timeSamples = {" + keys +
            "}\nuniform token[] xformOpOrder = [\"xformOp:translate\"]\n}\n";
  body += "}\n";
  for (int i = 1; i <= 8; ++i)
    body += "def Xform \"P" + std::to_string(i) + "\" { def Xform \"c\" (references = </P" + std::to_string(i - 1) + ">) {} }\n";
  const auto s = imp::UsdSource{}.load(t.file("anim.usda", body, "defaultPrim = \"P8\""));
  REQUIRE(s.animations.size() == 1);
  // Translation, rotation and scale of 50 joints under nine roots.
  CHECK(s.animations[0].channels.size() == 1350);
}

TEST_CASE("usd: nesting is bounded in prims, dictionaries and joints") {
  TempScene t;
  CHECK_NOTHROW(imp::UsdSource{}.load(t.file("ok.usda", repeated("def Xform \"R\" {\n", 200) + repeated("}\n", 200))));
  CHECK_THROWS(imp::UsdSource{}.load(t.file("prims.usda", repeated("def Xform \"R\" {\n", 20000) + repeated("}\n", 20000))));
  CHECK_THROWS(imp::UsdSource{}.load(t.file("dict.usda", "def Xform \"R\" {}",
                                           "customLayerData = {" + repeated("dictionary a = {", 20000) + repeated("}", 20001))));
  const std::string identity = "[((1,0,0,0),(0,1,0,0),(0,0,1,0),(0,0,0,1))]\n";
  // The skinned mesh is left out.
  const auto joints = imp::UsdSource{}.load(t.file(
      "joint.usda", "def SkelRoot \"R\" (prepend apiSchemas=[\"SkelBindingAPI\"]) { def Skeleton \"S\" {\nuniform token[] joints=[\"a" +
                        repeated("/a", 30000) + "\"]\nuniform matrix4d[] bindTransforms=" + identity +
                        "uniform matrix4d[] restTransforms=" + identity +
                        "}\ndef Mesh \"M\" (prepend apiSchemas=[\"SkelBindingAPI\"]) {\n" + kTriangle +
                        "rel skel:skeleton=</R/S>\n"
                        "int[] primvars:skel:jointIndices=[0,0,0] (elementSize=1 interpolation=\"vertex\")\n"
                        "float[] primvars:skel:jointWeights=[1,1,1] (elementSize=1 interpolation=\"vertex\")\n} }"));
  CHECK(joints.nodes.size() < 1000);
  CHECK(!joints.warnings.empty());
  // An attribute with no name.
  CHECK_THROWS(imp::UsdSource{}.load(t.file("name.usda", "def Xform \"R\" { custom int[][] x = 1 }")));
}

TEST_CASE("usd: layers and textures outside the model's directory are not read") {
  TempScene t;
  std::filesystem::copy_file(t.file("mesh.usda", "def Mesh \"R\" {\n" + kTriangle + "}"), t.dir / "outside.usda");
  const auto meshes = [&](const std::string &asset) {
    const auto s = imp::UsdSource{}.load(t.file("root.usda", "def Xform \"R\" { def Mesh \"M\" (references = @" + asset + "@</R>) {} }"));
    return s.meshes.size();
  };
  CHECK(meshes("./mesh.usda") == 1);
  CHECK(meshes("../outside.usda") == 0);
  CHECK(meshes((t.dir / "outside.usda").string()) == 0);

  const auto textured = [&](const std::string &file) {
    return imp::UsdSource{}.load(t.file(
        "textured.usda",
        "def Xform \"R\" { def Mesh \"M\" {\n" + kTriangle +
            "rel material:binding=</R/Mat>\ntexCoord2f[] primvars:st=[(0,0),(1,0),(0,1)] (interpolation=\"vertex\")\n}\n"
            "def Material \"Mat\" { token outputs:surface.connect=</R/Mat/S.outputs:surface>\n"
            "def Shader \"S\" { uniform token info:id=\"UsdPreviewSurface\"\n"
            "color3f inputs:diffuseColor.connect=</R/Mat/T.outputs:rgb>\ntoken outputs:surface\n}\n"
            "def Shader \"T\" { uniform token info:id=\"UsdUVTexture\"\nasset inputs:file=@" + file + "@\n"
            "float2 inputs:st.connect=</R/Mat/P.outputs:result>\nfloat3 outputs:rgb\n}\n"
            "def Shader \"P\" { uniform token info:id=\"UsdPrimvarReader_float2\"\nstring inputs:varname=\"st\"\n"
            "float2 outputs:result\n} } }"));
  };
  CHECK(textured("./mesh.usda").embedded.size() == 1);
  CHECK(textured((t.dir / "outside.usda").string()).embedded.empty());
}

#ifndef _WIN32
TEST_CASE("usd: a model's path is opened as written, not expanded by a shell") {
  TempScene t;
  const std::string body = "def Mesh \"R\" {\n" + kTriangle + "}";
  REQUIRE(::setenv("X3D_USD_TEST", "other", 1) == 0);
  t.file("other.usda", "def Xform \"R\" {}");
  CHECK(imp::UsdSource{}.load(t.file("$X3D_USD_TEST.usda", body)).meshes.size() == 1);
  CHECK(imp::UsdSource{}.load(t.file("a\\b `c` \"d\".usda", body)).meshes.size() == 1);
  ::unsetenv("X3D_USD_TEST");
}
#endif

TEST_CASE("usd: joint weights without a skeleton load as a rigid mesh") {
  // The skeleton index stayed -1 and was used.
  TempScene t;
  const auto s = imp::UsdSource{}.load(
      t.file("weights.usda", "def Mesh \"R\" (prepend apiSchemas=[\"SkelBindingAPI\"]) {\n" + kTriangle +
                                 "int[] primvars:skel:jointIndices=[0,0,0] (elementSize=1 interpolation=\"vertex\")\n"
                                 "float[] primvars:skel:jointWeights=[1,1,1] (elementSize=1 interpolation=\"vertex\")\n}"));
  REQUIRE(s.meshes.size() == 1);
  CHECK(s.skins.empty());
}

TEST_CASE("usd: a plain dome light becomes a uniform EnvironmentLight, one with an image is reported") {
  TempScene t;
  const std::string path = t.file("dome.usda",
      "def Xform \"R\" {\n"
      "def DomeLight \"Sky\" { color3f inputs:color=(0.5,0.75,1)\nfloat inputs:intensity=2 }\n"
      "def DomeLight \"Studio\" { asset inputs:texture:file=@./studio.hdr@ }\n"
      "def DistantLight \"Sun\" (prepend apiSchemas=[\"ShadowAPI\"]) { bool inputs:shadow:enable=true }\n"
      "def DistantLight \"Lit\" (prepend apiSchemas=[\"ShadowAPI\"]) { }\n"
      "def DomeLight \"Moving\" { asset inputs:texture:file.timeSamples={0: @./sky0.hdr@} }\n"
      "def DomeLight_1 \"Newer\" { }\n"
      "def DistantLight \"Fill\" { }\n}");
  const imp::ImportScene s = imp::UsdSource{}.load(path);
  REQUIRE(s.lights.size() == 4);
  CHECK(s.lights[0].kind == imp::ImportLight::Kind::Environment);
  CHECK_FALSE(s.lights[0].shadows);
  CHECK(s.lights[1].shadows);
  CHECK(s.lights[2].shadows);
  CHECK_FALSE(s.lights[3].shadows);
  for (const char *text : {"studio.hdr", "'Moving'", "DomeLight_1"}) {
    CAPTURE(text);
    CHECK(std::count_if(s.warnings.begin(), s.warnings.end(), [&](const auto &w) {
            return w.effect == imp::ImportWarning::Effect::Dropped && w.message.find(text) != std::string::npos;
          }) == 1);
  }

  const x3d::runtime::X3DDocument out = imp::emitDocument(s, {});
  CHECK(out.version == "4.1");
  const auto sky = std::dynamic_pointer_cast<x3d::nodes::EnvironmentLight>(out.scene.resolve("Sky_light"));
  REQUIRE(sky);
  CHECK(sky->getIntensity() == doctest::Approx(2.0f));
  CHECK(sky->getColor().g == doctest::Approx(0.75f));
  CHECK(sky->getSpecularTexture());
  // The runtime reads it as the radiance 1 that color and intensity multiply.
  x3d::runtime::extract::EnvironmentLightDesc desc;
  desc.diffuseCoefficients = sky->getDiffuseCoefficients();
  const auto coefficients = x3d::runtime::extract::irradianceCoefficients(desc);
  REQUIRE(coefficients);
  for (const x3d::core::SFVec3f &d : {x3d::core::SFVec3f{0, 1, 0}, x3d::core::SFVec3f{0.6f, 0, -0.8f}})
    CHECK(x3d::runtime::extract::evalIrradiance(*coefficients, d).x == doctest::Approx(1.0f).epsilon(1e-4));
  const auto report = sdk::validate(out);
  for (const auto &d : report.diagnostics) INFO(d.message);
  CHECK(report.valid());
}

TEST_CASE("usd: a normal map that turns green over keeps its scale and bias") {
  TempScene t;
  const auto load = [&](const std::string &name, const std::string &scaleAndBias) {
    return imp::UsdSource{}.load(t.file(name,
        "def Xform \"R\" {\ndef Material \"M\" {\ntoken outputs:surface.connect=</R/M/S.outputs:surface>\n"
        "def Shader \"S\" { uniform token info:id=\"UsdPreviewSurface\"\n"
        "normal3f inputs:normal.connect=</R/M/T.outputs:rgb>\ntoken outputs:surface }\n"
        "def Shader \"T\" { uniform token info:id=\"UsdUVTexture\"\nasset inputs:file=@./n.png@\n" +
            scaleAndBias +
            "float3 outputs:rgb }\n}\n"
            "def Mesh \"Tri\" (prepend apiSchemas=[\"MaterialBindingAPI\"]) {\n" + kTriangle +
            "rel material:binding=</R/M>\n}\n}"));
  };
  std::ofstream(t.dir / "model" / "n.png", std::ios::binary) << "png";
  const imp::ImportScene usual = load("usual.usda", "float4 inputs:scale=(2,2,2,1)\nfloat4 inputs:bias=(-1,-1,-1,0)\n");
  REQUIRE(usual.materials.size() == 1);
  REQUIRE(usual.materials[0].textures.normal);
  CHECK_FALSE(usual.materials[0].textures.normal->packedIndex);

  const imp::ImportScene turned = load("turned.usda", "float4 inputs:scale=(2,-2,2,1)\nfloat4 inputs:bias=(-1,1,-1,0)\n");
  REQUIRE(turned.materials.size() == 1);
  REQUIRE(turned.materials[0].textures.normal);
  REQUIRE(turned.materials[0].textures.normal->packedIndex);
  REQUIRE(turned.packed.size() == 1);
  const auto &c = turned.packed[0].channels;
  CHECK(c[0].scale == 1.0f);
  CHECK(c[0].bias == 0.0f);
  CHECK(c[1].channel == 1);
  CHECK(c[1].scale == -1.0f);
  CHECK(c[1].bias == 1.0f);
  CHECK(turned.packed[0].fallback);
  for (const auto &w : turned.warnings) CHECK(w.message.find("normal") == std::string::npos);
  const imp::ImportScene strong = load("strong.usda", "float4 inputs:scale=(6,6,2,1)\nfloat4 inputs:bias=(-3,-3,-1,0)\n");
  CHECK(std::count_if(strong.warnings.begin(), strong.warnings.end(), [](const auto &w) {
          return w.message.find("normals are clipped") != std::string::npos;
        }) == 1);
}
