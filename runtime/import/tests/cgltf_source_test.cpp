// cgltf_source_test.cpp — the built-in glTF backend: the committed twobox.glb
// and small .gltf files written by the tests (buffers as data: URIs).
#include "AssetImport.hpp"
#include "gltf/CgltfSource.hpp"

#include "x3d/sdk.hpp"

#include "doctest/doctest.h"

#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace imp = x3d::runtime::importer;
namespace fs = std::filesystem;
namespace sdk = x3d::sdk;

namespace {

std::string base64(const std::vector<std::uint8_t> &in) {
  static const char *t = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  for (std::size_t i = 0; i < in.size(); i += 3) {
    const std::uint32_t n = (std::uint32_t(in[i]) << 16) | (i + 1 < in.size() ? std::uint32_t(in[i + 1]) << 8 : 0) |
                            (i + 2 < in.size() ? std::uint32_t(in[i + 2]) : 0);
    out += t[(n >> 18) & 63];
    out += t[(n >> 12) & 63];
    out += i + 1 < in.size() ? t[(n >> 6) & 63] : '=';
    out += i + 2 < in.size() ? t[n & 63] : '=';
  }
  return out;
}

/// Little-endian float32 / uint16 packing into one buffer.
struct Buffer {
  std::vector<std::uint8_t> bytes;
  std::size_t floats(std::initializer_list<float> v) {
    const std::size_t at = bytes.size();
    for (float f : v) {
      std::uint8_t b[4];
      std::memcpy(b, &f, 4);
      bytes.insert(bytes.end(), b, b + 4);
    }
    return at;
  }
  std::size_t shorts(std::initializer_list<std::uint16_t> v) {
    const std::size_t at = bytes.size();
    for (std::uint16_t s : v) {
      bytes.push_back(static_cast<std::uint8_t>(s & 0xff));
      bytes.push_back(static_cast<std::uint8_t>(s >> 8));
    }
    while (bytes.size() % 4) bytes.push_back(0);
    return at;
  }
  std::string uri() const { return "data:application/octet-stream;base64," + base64(bytes); }
};

std::string write(const std::string &name, const std::string &json) {
  const fs::path dir = fs::temp_directory_path() / "x3d_import_cgltf";
  fs::create_directories(dir);
  const fs::path p = dir / name;
  std::ofstream(p) << json;
  return p.string();
}

/// A one-triangle glTF: POSITION (0), TEXCOORD_0 (1), indices (2), plus
/// whatever accessors `extraAccessors` adds (starting at index 3).
std::string triangleGltf(Buffer &b, const std::string &primitiveExtra, const std::string &rest,
                         const std::string &extraAccessors = "", const std::string &extraViews = "") {
  const std::size_t pos = b.floats({0, 0, 0, 1, 0, 0, 0, 1, 0});
  const std::size_t uv = b.floats({0, 0, 1, 0, 0, 1});
  const std::size_t idx = b.shorts({0, 1, 2});
  return std::string("{\"asset\":{\"version\":\"2.0\"},\"buffers\":[{\"byteLength\":") +
         std::to_string(b.bytes.size()) + ",\"uri\":\"" + b.uri() +
         "\"}],\"bufferViews\":[{\"buffer\":0,\"byteOffset\":" + std::to_string(pos) +
         ",\"byteLength\":36},"
         "{\"buffer\":0,\"byteOffset\":" + std::to_string(uv) +
         ",\"byteLength\":24},{\"buffer\":0,\"byteOffset\":" + std::to_string(idx) + ",\"byteLength\":6}" +
         extraViews +
         "],\"accessors\":[{\"bufferView\":0,\"componentType\":5126,\"count\":3,\"type\":\"VEC3\","
         "\"min\":[0,0,0],\"max\":[1,1,0]},{\"bufferView\":1,\"componentType\":5126,\"count\":3,"
         "\"type\":\"VEC2\"},{\"bufferView\":2,\"componentType\":5123,\"count\":3,\"type\":\"SCALAR\"}" +
         extraAccessors +
         "],\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0,\"TEXCOORD_0\":1},\"indices\":2" +
         primitiveExtra + "}]}],\"nodes\":[{\"mesh\":0,\"name\":\"tri\"}],\"scenes\":[{\"nodes\":[0]}],\"scene\":0" +
         rest + "}";
}

} // namespace

TEST_CASE("cgltf: twobox.glb carries meshes, material, texture, camera and light") {
  imp::CgltfSource src;
  const imp::ImportScene s = src.load(std::string(X3D_IMPORT_FIXTURES) + "/twobox.glb");
  REQUIRE(s.meshes.size() == 1);
  CHECK(s.meshes[0].indices.size() == 36);
  CHECK(s.meshes[0].positions.size() == 24);
  CHECK(s.meshes[0].normals.size() == 24);
  REQUIRE(s.meshes[0].uvSets.size() == 1);
  CHECK(s.meshes[0].uvSets[0].size() == 24);
  REQUIRE(s.materials.size() == 1);
  REQUIRE(s.materials[0].pbr.has_value());
  CHECK(s.materials[0].pbr->metallic == doctest::Approx(0.0f));
  CHECK(s.materials[0].pbr->roughness == doctest::Approx(0.6f));
  CHECK(s.materials[0].textures.baseColor.has_value());
  CHECK(s.embedded.size() == 1);
  CHECK(s.nodes.size() == 4);
  REQUIRE(s.roots.size() == 1);
  CHECK(s.nodes[static_cast<std::size_t>(s.roots[0])].childIndices.size() == 3);
  REQUIRE(s.cameras.size() == 1);
  CHECK(s.cameras[0].yfov == doctest::Approx(0.7853982f));
  REQUIRE(s.lights.size() == 1);
  CHECK(s.lights[0].kind == imp::ImportLight::Kind::Point);
  CHECK(s.lights[0].range == doctest::Approx(20.0f));
}

TEST_CASE("cgltf: texture coordinates flip to X3D's bottom-left origin") {
  Buffer b;
  const imp::ImportScene s = imp::CgltfSource{}.load(write("flip.gltf", triangleGltf(b, "", "")));
  REQUIRE(s.meshes.size() == 1);
  const auto &uv = s.meshes[0].uvSets.at(0);
  CHECK(uv[0].y == doctest::Approx(1.0f));
  CHECK(uv[2].y == doctest::Approx(0.0f));
  CHECK(uv[1].x == doctest::Approx(1.0f));
}

TEST_CASE("cgltf: an unsupported required extension is refused") {
  Buffer b;
  const std::string path =
      write("required.gltf", triangleGltf(b, "", ",\"extensionsUsed\":[\"KHR_draco_mesh_compression\"],"
                                                 "\"extensionsRequired\":[\"KHR_draco_mesh_compression\"]"));
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(path), doctest::Contains("KHR_draco_mesh_compression"),
                       std::runtime_error);
}

TEST_CASE("cgltf: an accessor without a buffer view cannot claim more elements than the file backs") {
  // A few hundred bytes of JSON once sized a 4.8 GB POSITION array.
  const std::string bomb =
      "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0]}],\"nodes\":[{\"mesh\":0}],"
      "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0}}]}],"
      "\"accessors\":[{\"componentType\":5126,\"count\":400000000,\"type\":\"VEC3\","
      "\"min\":[0,0,0],\"max\":[0,0,0]}]}";
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(write("zero_bomb.gltf", bomb)),
                       doctest::Contains("no buffer view"), std::runtime_error);

  // A zero-filled morph target sized like its POSITION accessor still loads.
  Buffer b;
  const imp::ImportScene s = imp::CgltfSource{}.load(write(
      "zero_target.gltf",
      triangleGltf(b, ",\"targets\":[{\"POSITION\":3}]", "",
                   ",{\"componentType\":5126,\"count\":3,\"type\":\"VEC3\"}")));
  REQUIRE(s.meshes.size() == 1);
  REQUIRE(s.meshes[0].morphTargets.size() == 1);
  CHECK(s.meshes[0].morphTargets[0].positions.size() == 3);
}

TEST_CASE("cgltf: a buffer view past its buffer is refused before sparse indices are read") {
  // cgltf_validate read these sparse indices from past the end of a 1-byte
  // buffer before it compared the views with the buffer (ASan heap overflow).
  Buffer b;
  const std::string json = triangleGltf(
      b, ",\"targets\":[{\"POSITION\":3}]", "",
      ",{\"componentType\":5126,\"count\":3,\"type\":\"VEC3\",\"sparse\":{\"count\":1,"
      "\"indices\":{\"bufferView\":3,\"componentType\":5123},\"values\":{\"bufferView\":4}}}",
      ",{\"buffer\":0,\"byteOffset\":4096,\"byteLength\":2},{\"buffer\":0,\"byteOffset\":0,\"byteLength\":12}");
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(write("view_past_buffer.gltf", json)),
                       doctest::Contains("past the end of its buffer"), std::runtime_error);
}

TEST_CASE("cgltf: accessors misaligned to their component size are refused") {
  Buffer b;
  // A float accessor at byte offset 2, and a float view with a byte stride of 11.
  const std::string offset = triangleGltf(
      b, ",\"targets\":[{\"POSITION\":3}]", "",
      ",{\"bufferView\":0,\"byteOffset\":2,\"componentType\":5126,\"count\":2,\"type\":\"VEC3\"}");
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(write("misaligned_offset.gltf", offset)),
                       doctest::Contains("not aligned"), std::runtime_error);
  Buffer c;
  const std::string stride = triangleGltf(
      c, ",\"targets\":[{\"POSITION\":3}]", "",
      ",{\"bufferView\":3,\"componentType\":5126,\"count\":2,\"type\":\"VEC3\"}",
      ",{\"buffer\":0,\"byteOffset\":0,\"byteLength\":36,\"byteStride\":11}");
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(write("misaligned_stride.gltf", stride)),
                       doctest::Contains("not aligned"), std::runtime_error);
}

TEST_CASE("cgltf: a joint index past int's range names no joint") {
  // JOINTS_0 as 32-bit indices of 0xFFFFFFFF went through float into int (UBSan).
  Buffer b; // triangleGltf appends the triangle after these two blocks
  b.bytes.assign(48, 0xFF);
  const std::size_t weights = b.floats({1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0});
  std::string json = triangleGltf(
      b, "", "",
      ",{\"bufferView\":3,\"componentType\":5125,\"count\":3,\"type\":\"VEC4\"},"
      "{\"bufferView\":4,\"componentType\":5126,\"count\":3,\"type\":\"VEC4\"}",
      ",{\"buffer\":0,\"byteOffset\":0,\"byteLength\":48},{\"buffer\":0,\"byteOffset\":" + std::to_string(weights) +
          ",\"byteLength\":48}");
  const std::string attrs = "\"TEXCOORD_0\":1";
  json.replace(json.find(attrs), attrs.size(), attrs + ",\"JOINTS_0\":3,\"WEIGHTS_0\":4");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("joint_range.gltf", json));
  REQUIRE(s.meshes.size() == 1);
  REQUIRE(s.meshes[0].influences.size() == 3);
  for (const auto &vertex : s.meshes[0].influences) CHECK(vertex.empty());
}

TEST_CASE("cgltf: KHR_texture_transform is baked into a texture coordinate set") {
  Buffer b;
  const std::string json = triangleGltf(
      b, ",\"material\":0",
      ",\"extensionsUsed\":[\"KHR_texture_transform\"],"
      "\"images\":[{\"uri\":\"tex.png\"}],\"textures\":[{\"source\":0}],"
      "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,"
      "\"extensions\":{\"KHR_texture_transform\":{\"offset\":[0.5,0],\"scale\":[2,2]}}}}}]");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("transform.gltf", json));
  REQUIRE(s.materials.size() == 1);
  REQUIRE(s.materials[0].textures.baseColor);
  const int set = s.materials[0].textures.baseColor->uvSet;
  CHECK(set == 1);
  REQUIRE(s.meshes[0].uvSets.size() == 2);
  // glTF (u, v) = (1, 0) -> (2*1 + 0.5, 2*0) = (2.5, 0) -> X3D t = 1 - 0 = 1.
  CHECK(s.meshes[0].uvSets[1][1].x == doctest::Approx(2.5f));
  CHECK(s.meshes[0].uvSets[1][1].y == doctest::Approx(1.0f));
  CHECK(*s.materials[0].textures.baseColor->externalPath == "tex.png");
}

TEST_CASE("cgltf: KHR_animation_pointer channels target material properties") {
  Buffer b;
  const std::size_t t = b.floats({0, 1});
  const std::size_t c = b.floats({1, 0, 0, 1, 0, 0, 1, 1});
  const std::string json = triangleGltf(
      b, ",\"material\":0",
      ",\"extensionsUsed\":[\"KHR_animation_pointer\"],\"materials\":[{\"name\":\"m\"}],"
      "\"animations\":[{\"name\":\"fade\",\"samplers\":[{\"input\":3,\"output\":4}],"
      "\"channels\":[{\"sampler\":0,\"target\":{\"path\":\"pointer\",\"extensions\":"
      "{\"KHR_animation_pointer\":{\"pointer\":\"/materials/0/pbrMetallicRoughness/baseColorFactor\"}}}}]}]",
      ",{\"bufferView\":3,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1]},"
      "{\"bufferView\":4,\"componentType\":5126,\"count\":2,\"type\":\"VEC4\"}",
      ",{\"buffer\":0,\"byteOffset\":" + std::to_string(t) + ",\"byteLength\":8},{\"buffer\":0,\"byteOffset\":" +
          std::to_string(c) + ",\"byteLength\":32}");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("pointer.gltf", json));
  REQUIRE(s.animations.size() == 1);
  REQUIRE(s.animations[0].channels.size() == 1);
  const auto &ch = s.animations[0].channels[0];
  CHECK(ch.path == imp::AnimationChannel::Path::MaterialBaseColor);
  CHECK(ch.target == 0);
  CHECK(ch.times.size() == 2);
  CHECK(ch.values.size() == 8);
}

TEST_CASE("cgltf: EXT_mesh_gpu_instancing gives one child node per instance") {
  // Enough instances that s_.nodes reallocates while they are appended.
  constexpr int kCount = 40;
  Buffer b;
  std::vector<float> tr;
  for (int k = 0; k < kCount; ++k) tr.insert(tr.end(), {float(k), 0, 0});
  std::string json = triangleGltf(
      b, "", ",\"extensionsUsed\":[\"EXT_mesh_gpu_instancing\"]",
      ",{\"bufferView\":3,\"componentType\":5126,\"count\":" + std::to_string(kCount) +
          ",\"type\":\"VEC3\"}",
      "");
  // Append the translation view's bytes after triangleGltf laid out its own.
  const std::size_t at = b.bytes.size();
  for (float f : tr) {
    std::uint8_t c[4];
    std::memcpy(c, &f, 4);
    b.bytes.insert(b.bytes.end(), c, c + 4);
  }
  const std::string oldBuffer = json.substr(json.find("\"buffers\""),
                                            json.find("\"bufferViews\"") - json.find("\"buffers\""));
  json.replace(json.find(oldBuffer), oldBuffer.size(),
               "\"buffers\":[{\"byteLength\":" + std::to_string(b.bytes.size()) + ",\"uri\":\"" +
                   b.uri() + "\"}],");
  json.replace(json.find("],\"accessors\""), 1,
               ",{\"buffer\":0,\"byteOffset\":" + std::to_string(at) +
                   ",\"byteLength\":" + std::to_string(tr.size() * 4) + "}]");
  json.replace(json.find("{\"mesh\":0,\"name\":\"tri\"}"), std::string("{\"mesh\":0,\"name\":\"tri\"}").size(),
               "{\"mesh\":0,\"name\":\"tri\",\"extensions\":{\"EXT_mesh_gpu_instancing\":"
               "{\"attributes\":{\"TRANSLATION\":3}}}}");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("instancing.gltf", json));
  REQUIRE(s.nodes.size() == 1 + kCount);
  const auto &parent = s.nodes[0];
  CHECK(parent.meshIndices.empty());
  REQUIRE(parent.childIndices.size() == kCount);
  for (int k = 0; k < kCount; ++k) {
    const auto &inst = s.nodes[static_cast<std::size_t>(parent.childIndices[static_cast<std::size_t>(k)])];
    CHECK(inst.name == "tri_instance" + std::to_string(k));
    CHECK(inst.meshIndices.size() == 1);
    REQUIRE(inst.trs.has_value());
    CHECK(inst.trs->translation.x == doctest::Approx(float(k)));
  }
  // And it emits: one Transform per instance, the mesh shared by USE.
  const auto doc = imp::importScene(s, ".", [] {
    imp::ImportOptions o;
    o.textures = false;
    return o;
  }());
  CHECK(sdk::XmlWriter{}.writeDocument(doc.document).find("tri_instance39") != std::string::npos);
}

TEST_CASE("cgltf: transmission is read, and other unread extensions are reported") {
  Buffer b;
  const std::string json = triangleGltf(
      b, ",\"material\":0",
      ",\"extensionsUsed\":[\"KHR_materials_transmission\",\"KHR_materials_sheen\","
      "\"KHR_materials_volume\"],\"materials\":[{\"extensions\":{"
      "\"KHR_materials_transmission\":{\"transmissionFactor\":0.6},"
      "\"KHR_materials_sheen\":{\"sheenColorFactor\":[1,1,1]}}}]");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("transmission.gltf", json));
  REQUIRE(s.materials.size() == 1);
  CHECK(s.materials[0].transmission == doctest::Approx(0.6f));
  auto warned = [&](const std::string &ext) {
    for (const auto &w : s.warnings)
      if (w.find(ext) != std::string::npos) return true;
    return false;
  };
  CHECK(warned("KHR_materials_sheen"));
  CHECK(warned("KHR_materials_volume"));
  CHECK_FALSE(warned("KHR_materials_transmission"));
}

TEST_CASE("cgltf: a default scene with only environment extras imports no other scene's nodes") {
  const auto path = write("empty-environment.gltf", R"({
    "asset":{"version":"2.0"}, "scene":1,
    "nodes":[{"camera":0,"extras":{"x3d":{"localFogs":[{"visibilityRange":12}]}}}],
    "cameras":[{"type":"perspective","perspective":{"yfov":1,"znear":0.1}}],
    "scenes":[{"nodes":[0],"extras":{"x3d":{"fog":{"visibilityRange":10}}}},
              {"extras":{"x3d":{"background":{"skyColor":[[0.5,0,0]]}}}}]
  })");
  const auto result = imp::importFile(path);
  REQUIRE(result.scene.background);
  CHECK(result.scene.background->skyColor.at(0).x == 0.5f);
  CHECK_FALSE(result.scene.fog);
  CHECK(result.report.emit.viewpoints == 0);
  REQUIRE(result.document.scene.rootNodes.size() == 1);
  CHECK(result.document.scene.rootNodes[0]->nodeTypeName() == "Background");
}

TEST_CASE("cgltf: invalid gradient stops and image indices leave valid environment fields usable") {
  const auto path = write("partial-environment.gltf", R"({
    "asset":{"version":"2.0"}, "images":[{"uri":"sky.png"}],
    "scenes":[{"extras":{"x3d":{"fog":{"color":[1e50,0,0],"visibilityRange":-3},
      "localFogs":[false,null,{"color":[1,0,0],"visibilityRange":4}],
      "background":{"skyColor":[[1,0,0],false,[0,1,0]],"skyAngle":[0.5],
                    "groundColor":[[1,0,0],[0,0,1]],"groundAngle":[2],
                    "transparency":0.25,"rotation":[0,9,0,0],
                    "faces":{"left":0,"front":-1,"back":1,"right":0.5,"top":"0","bottom":null}}
    }}}]})");
  imp::ImportOptions options;
  options.textures = false;
  auto result = imp::importFile(path, options);
  REQUIRE(result.scene.background);
  const auto &faces = result.scene.background->faces;
  REQUIRE(faces[2]);
  CHECK(faces[2]->externalPath == "sky.png");
  for (std::size_t i : {0, 1, 3, 4, 5}) CHECK_FALSE(faces[i]);
  auto session = sdk::RuntimeSession::create(std::move(result.document));
  auto &ex = session->extractor();
  const auto bg = ex.background();
  REQUIRE(bg.skyColor.size() == 1);
  CHECK(bg.skyColor[0] == x3d::core::SFColor{0, 0, 0});
  CHECK(bg.skyAngle.empty());
  CHECK(bg.groundAngle.empty());
  CHECK(bg.groundColor.empty());
  CHECK(bg.orientation.m == sdk::Mat4::identity().m);
  CHECK(bg.transparency == 0.25f);
  CHECK_FALSE(bg.hasPanorama());
  CHECK(ex.fog().visibilityRange == 0);
  CHECK(ex.fog().color == x3d::core::SFColor{1, 1, 1});
  ex.fullSnapshot();
  REQUIRE(ex.snapshotLocalFogs().size() == 1);
  CHECK(ex.snapshotLocalFogs()[0].visibilityRange == 4);
}

TEST_CASE("cgltf: both panorama node types restore all six image slots") {
  std::string type = "Background";
  SUBCASE("URL faces") {}
  SUBCASE("texture faces") { type = "TextureBackground"; }
  const std::string json = R"({
    "asset":{"version":"2.0"},
    "images":[{"uri":"a.png"},{"uri":"b.png"},{"uri":"c.png"},
              {"uri":"d.png"},{"uri":"e.png"},{"uri":"f.png"}],
    "scenes":[{"extras":{"x3d":{"background":{"type":")" + type + R"(",
      "faces":{"front":5,"back":4,"left":3,"right":2,"top":1,"bottom":0}
    }}}}]})";
  const auto scene = imp::CgltfSource{}.load(write("panorama-" + type + ".gltf", json));
  imp::TexturePlan plan;
  for (char c = 'a'; c <= 'f'; ++c) {
    const std::string uri = std::string(1, c) + ".png";
    plan.urlByKey.emplace(uri, "assets/" + uri);
  }
  imp::EmitOptions options;
  options.textures = &plan;
  auto session = sdk::RuntimeSession::create(imp::emitDocument(scene, options));
  const auto bg = session->extractor().background();
  REQUIRE(bg.node);
  CHECK(bg.node->nodeTypeName() == type);
  CHECK(bg.front.url == x3d::core::MFString{"assets/f.png"});
  CHECK(bg.back.url == x3d::core::MFString{"assets/e.png"});
  CHECK(bg.left.url == x3d::core::MFString{"assets/d.png"});
  CHECK(bg.right.url == x3d::core::MFString{"assets/c.png"});
  CHECK(bg.top.url == x3d::core::MFString{"assets/b.png"});
  CHECK(bg.bottom.url == x3d::core::MFString{"assets/a.png"});
}

TEST_CASE("cgltf: the largest float fog range survives JSON rounding and local scaling") {
  const auto path = write("large-range.gltf", R"({
    "asset":{"version":"2.0"}, "scenes":[{"nodes":[0],"extras":{"x3d":{
      "fog":{"visibilityRange":3.40282347e38}}}}],
    "nodes":[{"scale":[0.5,0.5,0.5],"extras":{"x3d":{
      "localFogs":[{"visibilityRange":3.40282347e38}]}}}]
  })");
  auto result = imp::importFile(path);
  CHECK_FALSE(result.report.emit.warnings.empty());
  auto session = sdk::RuntimeSession::create(std::move(result.document));
  auto &ex = session->extractor();
  ex.fullSnapshot();
  const float maxRange = std::numeric_limits<float>::max();
  CHECK(ex.fog().visibilityRange == maxRange);
  REQUIRE(ex.snapshotLocalFogs().size() == 1);
  CHECK(ex.snapshotLocalFogs()[0].visibilityRange == maxRange * 0.5f);
}

TEST_CASE("cgltf: only a complete HAnim marker folds palette entry zero") {
  std::string fields = R"("name":"Actor","loa":4,"version":"2.0","jointNames":{"1":"knee/left"})";
  bool marked = false;
  SUBCASE("older extras without optional identity fields") { marked = true; }
  SUBCASE("the highest LOA requires X3D 4.1") {
    fields.replace(fields.find("4"), 1, "5");
    marked = true;
  }
  SUBCASE("unknown version") { fields.replace(fields.find("2.0"), 3, "9.0"); }
  SUBCASE("out-of-range LOA") { fields.replace(fields.find("4"), 1, "6"); }
  SUBCASE("fractional LOA") { fields.replace(fields.find("4"), 1, "1.5"); }
  SUBCASE("joint-name map misses the palette joint") { fields.replace(fields.find("\"1\""), 3, "\"2\""); }
  SUBCASE("noncanonical node index") { fields.insert(fields.find("\"1\"") + 1, "0"); }
  SUBCASE("duplicate node index") { fields.insert(fields.find("\"1\""), "\"1\":\"other\","); }
  SUBCASE("frame appears in the joint-name map") { fields.insert(fields.find("\"1\""), "\"0\":\"root\","); }
  SUBCASE("info contains a non-string") { fields += R"(,"info":["actor",3])"; }
  SUBCASE("wrong configuration type") { fields += R"(,"skeletalConfiguration":false)"; }

  const std::string doc = R"({"asset":{"version":"2.0"},"nodes":[{"name":"Frame","children":[1],"extras":{"x3d":{"hanim":{)"
      + fields + R"(}}}},{"name":"Joint"}],"skins":[{"skeleton":0,"joints":[0,1]}],"scenes":[{"nodes":[0]}]})";
  const auto result = sdk::importFile(write("hanim.gltf", doc));
  REQUIRE(result.scene.skins.size() == 1);
  CHECK(result.scene.skins[0].hanim.has_value() == marked);
  // Applying the name map to the humanoid leaves the glTF node name available in the IR.
  CHECK(result.scene.nodes.at(1).name == "Joint");
  REQUIRE(result.document.scene.rootNodes.size() == 1);
  const auto *h = dynamic_cast<const x3d::nodes::HAnimHumanoid *>(result.document.scene.rootNodes[0].get());
  REQUIRE(h);
  REQUIRE(h->getJoints().size() == (marked ? 1 : 2));
  const auto *joint = dynamic_cast<const x3d::nodes::HAnimJoint *>(h->getJoints().back().get());
  REQUIRE(joint);
  CHECK(joint->getName() == (marked ? "knee/left" : "Joint"));
  CHECK(h->getName() == (marked ? "Actor" : "Humanoid"));
  CHECK(h->getInfo().empty());
  CHECK(h->getSkeletalConfiguration() == "BASIC");
  CHECK(result.document.version == (fields.find("\"loa\":5") == std::string::npos ? "4.0" : "4.1"));
}

TEST_CASE("cgltf: an ordinary skin sharing a marked frame keeps its palette joints") {
  const std::string doc = R"({
    "asset":{"version":"2.0"},
    "nodes":[{"name":"Frame","children":[1],"extras":{"x3d":{"hanim":{
      "name":"Actor","loa":1,"version":"2.0","jointNames":{"1":"mapped"}
    }}}},{"name":"Knee"}],
    "skins":[{"skeleton":0,"joints":[0,1]},{"joints":[0,1]}],
    "scenes":[{"nodes":[0]}]
  })";
  const auto result = sdk::importFile(write("shared_frame.gltf", doc));
  CHECK(result.report.emit.humanoids == 1);
  CHECK(result.report.emit.joints == 2);
  const auto *joint = dynamic_cast<const x3d::nodes::HAnimJoint *>(result.document.scene.resolve("Knee").get());
  REQUIRE(joint);
  CHECK(joint->getName() == "Knee");
}

TEST_CASE("cgltf: KHR_gaussian_splatting round-trips as an X3D 4.1 GaussianSplats node") {
  sdk::X3DDocument in = sdk::parseDocument(R"(<X3D profile='Full' version='4.1'><Scene>
    <Transform translation='0 1 0'>
      <GaussianSplats DEF='Cloud' colorSpace='LIN_REC709_DISPLAY'
        positions='0 0 0 1 2 3' scales='0.1 0.2 0.3 0.4 0.5 0.6'
        orientations='0 0 0 1 0 0.7071068 0 0.7071068' opacities='0.25 0.75'
        sphericalHarmonicsDegree0Coef0='0.1 0.2 0.3 -0.1 -0.2 -0.3'
        sphericalHarmonicsDegree1Coef0='1 1 1 2 2 2'
        sphericalHarmonicsDegree1Coef1='3 3 3 4 4 4'
        sphericalHarmonicsDegree1Coef2='5 5 5 6 6 6'/>
    </Transform></Scene></X3D>)",
                                           sdk::Encoding::XML);
  sdk::X3DExecutionContext ctx;
  ctx.buildSceneGraph(in.scene);
  ctx.buildFrom(in.scene);
  sdk::SceneExtractor ex(ctx, in.scene);
  const auto frame = ex.fullSnapshot();
  sdk::GltfWriteReport report;
  const std::string glb = sdk::writeGlb(ex, frame.added, {}, &report);
  CHECK(report.splats == 1);
  const fs::path dir = fs::temp_directory_path() / "x3d_import_cgltf";
  fs::create_directories(dir);
  const std::string path = (dir / "splats.glb").string();
  std::ofstream(path, std::ios::binary) << glb;

  const imp::ImportScene s = imp::CgltfSource{}.load(path);
  REQUIRE(s.meshes.size() == 1);
  REQUIRE(s.meshes[0].splats.has_value());
  CHECK(s.meshes[0].splats->sh.size() == 4); // degrees 0 and 1

  imp::ImportOptions options;
  options.textures = false;
  const auto out = imp::importFile(path, options);
  CHECK(out.report.emit.splats == 1);
  CHECK(out.document.version == "4.1");
  std::shared_ptr<const x3d::nodes::GaussianSplats> g;
  std::function<void(const std::shared_ptr<x3d::nodes::X3DNode> &)> find =
      [&](const std::shared_ptr<x3d::nodes::X3DNode> &n) {
        if (!n || g) return;
        if (auto c = std::dynamic_pointer_cast<const x3d::nodes::GaussianSplats>(n)) g = c;
        x3d::runtime::forEachChildNode(*n, [&](const x3d::core::FieldInfo &,
                                               const std::shared_ptr<x3d::nodes::X3DNode> &c) {
          find(c);
        });
      };
  for (const auto &root : out.document.scene.rootNodes) find(root);
  REQUIRE(g);
  CHECK(g->getColorSpace() == x3d::core::ColorSpaceChoices::LIN_REC709_DISPLAY);
  REQUIRE(g->getPositions().size() == 2);
  CHECK(g->getPositions()[1].z == doctest::Approx(3.0f));
  CHECK(g->getScales()[1].y == doctest::Approx(0.5f));
  CHECK(g->getOrientations()[1].y == doctest::Approx(0.7071068));
  CHECK(g->getOpacities()[0] == doctest::Approx(0.25f));
  CHECK(g->getSphericalHarmonicsDegree0Coef0()[1].z == doctest::Approx(-0.3f));
  CHECK(g->getSphericalHarmonicsDegree1Coef2()[1].x == doctest::Approx(6.0f));
  CHECK(g->getSphericalHarmonicsDegree2Coef0().empty());
}

TEST_CASE("cgltf: out-of-range TEXCOORD_n and texCoord indices are reported, not allocated") {
  Buffer b;
  std::string json = triangleGltf(
      b, ",\"material\":0",
      ",\"images\":[{\"uri\":\"tex.png\"}],\"textures\":[{\"source\":0}],"
      "\"materials\":[{\"pbrMetallicRoughness\":{\"baseColorTexture\":{\"index\":0,\"texCoord\":2000000000}}}]");
  const std::string from = "\"TEXCOORD_0\":1";
  json.replace(json.find(from), from.size(), from + ",\"TEXCOORD_2000000000\":1");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("texcoord_range.gltf", json));
  REQUIRE(s.meshes.size() == 1);
  CHECK(s.meshes[0].uvSets.size() == 1);
  REQUIRE(s.materials[0].textures.baseColor);
  CHECK(s.materials[0].textures.baseColor->uvSet == 0);
  int reported = 0;
  for (const auto &w : s.warnings)
    if (w.find("TEXCOORD_2000000000") != std::string::npos || w.find("texCoord 2000000000") != std::string::npos)
      ++reported;
  CHECK(reported == 2);
}
