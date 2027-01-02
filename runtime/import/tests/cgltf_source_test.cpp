// cgltf_source_test.cpp — the built-in glTF backend: the committed twobox.glb
// and small .gltf files written by the tests (buffers as data: URIs).
#include "AssetImport.hpp"
#ifdef X3D_CPP_BUILD_KTX2
#include "Ktx2TextureResolver.hpp"
#endif
#include "gltf/CgltfSource.hpp"
#include "gltf/vendor/meshoptimizer/meshoptimizer.h"

#include "x3d/sdk.hpp"

#include "doctest/doctest.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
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
  std::ofstream(p, std::ios::binary) << json;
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

// Supply the tangent bytes first, followed by normals and the usual triangle.
std::string tangentGltf(Buffer &b, int component, bool normal = true, int mode = 4) {
  const auto offset = std::to_string(b.floats({0, 0, 1, 0, 0, 1, 0, 0, 1}));
  const std::string extensions = component == 5126 ? "" :
      R"(,"extensionsUsed":["KHR_mesh_quantization"],"extensionsRequired":["KHR_mesh_quantization"])";
  std::string json = triangleGltf(b, R"(,"mode":)" + std::to_string(mode), extensions,
      R"(,{"bufferView":3,"componentType":)" + std::to_string(component) +
      R"(,"normalized":)" + (component == 5126 ? "false" : "true") + R"(,"count":3,"type":"VEC4"},)"
      R"({"bufferView":4,"componentType":5126,"count":3,"type":"VEC3"})",
      R"(,{"buffer":0,"byteLength":)" + offset + R"(},{"buffer":0,"byteOffset":)" + offset + R"(,"byteLength":36})");
  json.insert(json.find("\"POSITION\":0"), normal ? "\"TANGENT\":3,\"NORMAL\":4," : "\"TANGENT\":3,");
  return json;
}

struct MeshoptFixture {
  std::string extension;
  bool required = true;
  bool indexSequence = false;
  bool missingPayload = false;
  bool truncated = false;
  std::size_t positionStride = 12;
  std::size_t positionCount = 3;
  std::string indexFilter = "NONE";
  std::string filterOverride;
  std::string zeroFilterScale;
  std::size_t positionLength = 36;

  std::string gltf() const {
    Buffer plain, payload;
    std::string views;
    const auto addView = [&](const void *decoded, const void *encoded, std::size_t count,
                             std::size_t stride, std::size_t viewLength,
                             const std::string &mode, const std::string &filter,
                             std::size_t streamCount, std::size_t streamStride, bool truncate = false) {
      if (!views.empty()) views += ',';
      views += "{\"buffer\":0,\"byteOffset\":" + std::to_string(plain.bytes.size()) +
               ",\"byteLength\":" + std::to_string(viewLength);
      if (mode == "ATTRIBUTES") views += ",\"byteStride\":" + std::to_string(stride);
      const auto *bytes = static_cast<const std::uint8_t *>(decoded);
      plain.bytes.insert(plain.bytes.end(), bytes, bytes + count * stride);
      while (plain.bytes.size() % 4 != 0) plain.bytes.push_back(0);
      if (!extension.empty()) {
        const std::size_t offset = payload.bytes.size();
        std::size_t size;
        if (mode == "ATTRIBUTES") {
          payload.bytes.resize(offset + meshopt_encodeVertexBufferBound(count, stride));
          // EXT specifies vertex codec version 0, while KHR also accepts version 1.
          size = meshopt_encodeVertexBufferLevel(payload.bytes.data() + offset, payload.bytes.size() - offset,
                                                 encoded, count, stride, 2, extension.starts_with("EXT") ? 0 : 1);
        } else {
          const auto *indices = static_cast<const unsigned int *>(encoded);
          payload.bytes.resize(offset + meshopt_encodeIndexSequenceBound(count, 3) +
                               meshopt_encodeIndexBufferBound(3, 3));
          size = indexSequence
                     ? meshopt_encodeIndexSequence(payload.bytes.data() + offset, payload.bytes.size() - offset,
                                                   indices, count)
                     : meshopt_encodeIndexBuffer(payload.bytes.data() + offset, payload.bytes.size() - offset,
                                                 indices, count);
        }
        REQUIRE(size > 1);
        if (truncate) size /= 2;
        payload.bytes.resize(offset + size);
        views += ",\"extensions\":{\"" + extension + "\":{\"buffer\":1,\"byteOffset\":" + std::to_string(offset) +
                 ",\"byteLength\":" + std::to_string(size) + ",\"byteStride\":" + std::to_string(streamStride) +
                 ",\"count\":" + std::to_string(streamCount) + ",\"mode\":\"" + mode +
                 "\",\"filter\":\"" + filter + "\"}}";
      }
      views += '}';
    };

    const float positions[] = {0, 0, 0, 1, 0, 0, 0, 1, 0};
    const float uvs[] = {0, 0, 1, 0, 0, 1};
    const float normals[] = {0, 0, 1, 0, 0, 0, -1, 0, 0, 1, 0, 0};
    const float rotations[] = {0, 0, 0, 1, 0, 1, 0, 0};
    // Multiples of four survive the filter's integer YCoCg transform exactly.
    constexpr float channel = 252.0f / 255.0f;
    const float colors[] = {channel, 0, 0, 1, 0, channel, 0, 1, 0, 0, channel, 1};
    const std::int8_t normalBytes[] = {0, 0, 127, 0, 0, 0, -127, 0, 0, 127, 0, 0};
    const std::int16_t rotationBytes[] = {0, 0, 0, 32767, 0, 32767, 0, 0};
    const std::uint8_t colorBytes[] = {252, 0, 0, 255, 0, 252, 0, 255, 0, 0, 252, 255};
    std::uint32_t filteredUvs[6];
    std::uint8_t filteredNormals[12], filteredColors[12];
    std::uint16_t filteredRotations[8];
    meshopt_encodeFilterExp(filteredUvs, 3, 8, 24, uvs, meshopt_EncodeExpSeparate);
    meshopt_encodeFilterOct(filteredNormals, 3, 4, 8, normals);
    meshopt_encodeFilterQuat(filteredRotations, 2, 8, 16, rotations);
    meshopt_encodeFilterColor(filteredColors, 3, 4, 8, colors);
    if (zeroFilterScale == "OCTAHEDRAL") filteredNormals[2] = 0;
    if (zeroFilterScale == "COLOR") filteredColors[3] = 0;

    addView(positions, positions, 3, 12, positionLength, "ATTRIBUTES",
            filterOverride.empty() ? "NONE" : filterOverride, positionCount, positionStride, truncated);
    addView(uvs, filteredUvs, 3, 8, 24, "ATTRIBUTES", "EXPONENTIAL", 3, 8);
    addView(normalBytes, filteredNormals, 3, 4, 12, "ATTRIBUTES", "OCTAHEDRAL", 3, 4);
    const std::uint16_t indices[] = {0, 1, 2};
    const unsigned int indexInput[] = {0, 1, 2};
    addView(indices, indexInput, 3, 2, 6, indexSequence ? "INDICES" : "TRIANGLES", indexFilter, 3, 2);
    addView(rotationBytes, filteredRotations, 2, 8, 16, "ATTRIBUTES", "QUATERNION", 2, 8);
    const bool colorFilter = extension == "KHR_meshopt_compression";
    addView(colorBytes, colorFilter ? filteredColors : colorBytes, 3, 4, 12, "ATTRIBUTES",
            colorFilter ? "COLOR" : "NONE", 3, 4);
    Buffer times;
    times.floats({0, 1});
    views += ",{\"buffer\":2,\"byteLength\":8}";
    std::string buffers = "{\"byteLength\":" + std::to_string(std::max(positionLength, plain.bytes.size()));
    if (extension.empty()) buffers += ",\"uri\":\"" + plain.uri() + "\"";
    // The optional fallback intentionally uses different data.
    if (!extension.empty() && !required) {
      for (auto &byte : plain.bytes) byte = 0xff;
      buffers += ",\"uri\":\"" + plain.uri() + "\"";
    }
    const std::string compressedUri = extension.empty() || missingPayload ? "" : ",\"uri\":\"" + payload.uri() + "\"";
    buffers += "},{\"byteLength\":" + std::to_string(std::max<std::size_t>(1, payload.bytes.size())) + compressedUri +
               "},{\"byteLength\":8,\"uri\":\"" + times.uri() + "\"}";
    std::string extensions = ",\"extensionsUsed\":[\"KHR_mesh_quantization\"";
    if (!extension.empty()) extensions += ",\"" + extension + "\"";
    extensions += "]";
    extensions += ",\"extensionsRequired\":[\"KHR_mesh_quantization\"";
    if (!extension.empty() && required) extensions += ",\"" + extension + "\"";
    extensions += "]";
    return R"({"asset":{"version":"2.0"},"buffers":[)" + buffers + "],\"bufferViews\":[" + views + R"(],
      "accessors":[
        {"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
        {"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"},
        {"bufferView":2,"componentType":5120,"normalized":true,"count":3,"type":"VEC3"},
        {"bufferView":3,"componentType":5123,"count":3,"type":"SCALAR"},
        {"bufferView":4,"componentType":5122,"normalized":true,"count":2,"type":"VEC4"},
        {"bufferView":5,"componentType":5121,"normalized":true,"count":3,"type":"VEC4"},
        {"bufferView":6,"componentType":5126,"count":2,"type":"SCALAR","min":[0],"max":[1]}],
      "meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1,"NORMAL":2,"COLOR_0":5},"indices":3}]}],
      "nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}],"scene":0,
      "animations":[{"samplers":[{"input":6,"output":4}],
                     "channels":[{"sampler":0,"target":{"node":0,"path":"rotation"}}]}])" + extensions + '}';
  }
};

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

TEST_CASE("cgltf: meshopt modes and filters match the uncompressed mesh") {
  const auto baseline = imp::CgltfSource{}.load(write("meshopt-reference.gltf", MeshoptFixture{}.gltf()));
  for (const auto *extension : {"EXT_meshopt_compression", "KHR_meshopt_compression"}) {
    for (const bool indexSequence : {false, true}) {
      for (const bool required : {false, true}) {
        CAPTURE(indexSequence);
        CAPTURE(required);
        MeshoptFixture fixture;
        fixture.extension = extension;
        CAPTURE(fixture.extension);
        fixture.required = required;
        fixture.indexSequence = indexSequence;
        const auto scene = imp::CgltfSource{}.load(write("meshopt.gltf", fixture.gltf()));
        REQUIRE(scene.meshes.size() == 1);
        CHECK(scene.warnings.empty());
        const auto &mesh = scene.meshes.front();
        const auto &expected = baseline.meshes.at(0);
        CHECK(mesh.indices == expected.indices);
        REQUIRE(mesh.positions.size() == expected.positions.size());
        REQUIRE(mesh.normals.size() == expected.normals.size());
        REQUIRE(mesh.colors.size() == expected.colors.size());
        REQUIRE(mesh.uvSets.size() == 1);
        REQUIRE(mesh.uvSets.at(0).size() == expected.uvSets.at(0).size());
        for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
          CHECK(mesh.positions[i].x == expected.positions[i].x);
          CHECK(mesh.positions[i].y == expected.positions[i].y);
          CHECK(mesh.positions[i].z == expected.positions[i].z);
          CHECK(mesh.normals[i].x == expected.normals[i].x);
          CHECK(mesh.normals[i].y == expected.normals[i].y);
          CHECK(mesh.normals[i].z == expected.normals[i].z);
          CHECK(mesh.uvSets[0][i].x == expected.uvSets[0][i].x);
          CHECK(mesh.uvSets[0][i].y == expected.uvSets[0][i].y);
          CHECK(mesh.colors[i].x == expected.colors[i].x);
          CHECK(mesh.colors[i].y == expected.colors[i].y);
          CHECK(mesh.colors[i].z == expected.colors[i].z);
          CHECK(mesh.colors[i].w == expected.colors[i].w);
        }
        REQUIRE(scene.animations.size() == 1);
        REQUIRE(scene.animations.front().channels.size() == 1);
        CHECK(scene.animations.front().channels.front().values == baseline.animations.at(0).channels.at(0).values);
      }
    }
  }
}

TEST_CASE("cgltf: malformed meshopt buffer views fail cleanly") {
  MeshoptFixture fixture;
  fixture.extension = "EXT_meshopt_compression";
  SUBCASE("truncated payload") { fixture.truncated = true; }
  SUBCASE("wrong stride") { fixture.positionStride = 10; }
  SUBCASE("overflowing count") { fixture.positionCount = std::numeric_limits<std::size_t>::max() / 2; }
  SUBCASE("decoded size exceeds the import budget") {
    fixture.positionCount = (std::size_t{1} << 30) / 12;
    fixture.positionLength = fixture.positionCount * 12;
  }
  SUBCASE("filter on an index stream") { fixture.indexFilter = "EXPONENTIAL"; }
  SUBCASE("wrong color filter stride") {
    fixture.extension = "KHR_meshopt_compression";
    fixture.filterOverride = "COLOR";
  }
  SUBCASE("zero octahedral scale") { fixture.zeroFilterScale = "OCTAHEDRAL"; }
  SUBCASE("zero color scale") {
    fixture.extension = "KHR_meshopt_compression";
    fixture.zeroFilterScale = "COLOR";
  }
  SUBCASE("missing compressed buffer") { fixture.missingPayload = true; }
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(write("meshopt-invalid.gltf", fixture.gltf())),
                       doctest::Contains("glTF: meshopt buffer view"), std::runtime_error);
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
      write("required.gltf", triangleGltf(b, "", ",\"extensionsUsed\":[\"TEST_unsupported_extension\"],"
                                                 "\"extensionsRequired\":[\"TEST_unsupported_extension\"]"));
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(path), doctest::Contains("TEST_unsupported_extension"),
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

TEST_CASE("cgltf: a spot light with a soft edge is reported as approximated") {
  const std::string lights =
      R"({"asset":{"version":"2.0"},"extensionsUsed":["KHR_lights_punctual"],"scene":0,"scenes":[{"nodes":[0]}],
      "nodes":[{"extensions":{"KHR_lights_punctual":{"light":0}}}],"extensions":{"KHR_lights_punctual":{"lights":[
      {"type":"point"},{"type":"spot","spot":{"innerConeAngle":0.5,"outerConeAngle":0.50001}})";
  CHECK(imp::CgltfSource{}.load(write("hard_spot.gltf", lights + "]}}}")).warnings.empty());
  const auto s = imp::CgltfSource{}.load(write("soft_spot.gltf", lights + R"(,{"type":"spot"}]}}})"));
  REQUIRE(s.warnings.size() == 1);
  CHECK(s.warnings[0].content == imp::ImportWarning::Content::Light);
  CHECK(s.warnings[0].effect == imp::ImportWarning::Effect::Approximated);
  CHECK(s.warnings[0].message.find("1 spot light(s)") == 0);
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

TEST_CASE("cgltf: a data URI shorter than its buffer's byteLength is refused before it is allocated") {
  Buffer b;
  std::string json = triangleGltf(b, "", "");
  const std::string length = "{\"byteLength\":" + std::to_string(b.bytes.size());
  json.replace(json.find(length), length.size(), "{\"byteLength\":9223372036854775807");
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(write("long_claim.gltf", json)),
                       doctest::Contains("cannot load the buffers"), std::runtime_error);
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

TEST_CASE("cgltf: KHR_texture_basisu source selection and required extension") {
  const fs::path image = fs::path(X3D_REPO_ROOT) / "runtime/io/tests/fixtures/texture/ktx2/Dot_C.ktx2";
  std::ifstream f(image, std::ios::binary);
  const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
  REQUIRE_FALSE(bytes.empty());
  bool required = false;
  Buffer b;
  std::string imageJson = R"({"uri":"data:image/ktx2;base64,)" + base64(bytes) + R"("})";
  std::string extraView;
  SUBCASE("optional, with PNG fallback") {}
  SUBCASE("required, without fallback") { required = true; }
  SUBCASE("image in a buffer view") {
    b.bytes = bytes;
    while (b.bytes.size() % 4) b.bytes.push_back(0);
    extraView = R"(,{"buffer":0,"byteLength":)" + std::to_string(bytes.size()) + "}";
    imageJson = R"({"bufferView":3,"mimeType":"image/ktx2"})";
  }
#ifdef X3D_CPP_BUILD_KTX2
  bool corrupt = false;
  SUBCASE("corrupt KTX2 is reported as a texture failure") {
    corrupt = true;
    imageJson = R"({"uri":"data:image/ktx2;base64,AQID"})";
  }
#endif
  const std::string declarations = required ? R"(,"extensionsRequired":["KHR_texture_basisu"])" : "";
  const std::string fallback = required ? "" : R"("source":0,)";
  const auto path = write("texture-basisu.gltf", triangleGltf(b, R"(,"material":0)",
      declarations + R"(,"extensionsUsed":["KHR_texture_basisu"],"images":[{"uri":"fallback.png"},)" +
      imageJson + R"(],"textures":[{)" + fallback + R"("extensions":{"KHR_texture_basisu":{"source":1}}}],)"
      R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}])", "", extraView));
#ifdef X3D_CPP_BUILD_KTX2
  imp::ImportOptions opts;
  opts.outputPath = (fs::path(path).parent_path() / "out.x3d").string();
  opts.decoder = x3d::runtime::io::ktx2::makeKtx2TextureResolver();
  const auto imported = imp::importFile(path, opts);
  REQUIRE(imported.scene.embedded.size() == 1);
  CHECK(imported.scene.embedded.front().hintExt == "ktx2");
  REQUIRE(imported.scene.materials.at(0).textures.baseColor);
  CHECK(imported.scene.materials.at(0).textures.baseColor->embeddedIndex == 0);
  CHECK(imported.report.textures.failed.size() == (corrupt ? 1 : 0));
  CHECK(imported.report.textures.reencoded == (corrupt ? 0 : 1));
#else
  if (required) {
    CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(path), doctest::Contains("KHR_texture_basisu"),
                         std::runtime_error);
  } else {
    const auto scene = imp::CgltfSource{}.load(path);
    REQUIRE(scene.materials.at(0).textures.baseColor);
    CHECK(scene.materials.at(0).textures.baseColor->externalPath == "fallback.png");
    CHECK(scene.embedded.empty());
  }
#endif
}

TEST_CASE("cgltf: EXT_texture_webp gives the image where there is no PNG or JPEG") {
  const auto load = [](const std::string &texture, const std::string &declared = "extensionsUsed") {
    Buffer b;
    return imp::CgltfSource{}.load(write("texture-webp.gltf", triangleGltf(b, R"(,"material":0)",
        ",\"" + declared + R"(":["EXT_texture_webp"],"images":[{"uri":"a.png"},{"uri":"data:image/webp;base64,UklGRg=="},)"
        R"({"uri":"a.webp"}],"textures":[{)" + texture + R"(}],)"
        R"("materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}}}])")));
  };
  const std::string webp = R"("extensions":{"EXT_texture_webp":{"source":)";
  const auto base = [](const imp::ImportScene &s) { return s.materials.at(0).textures.baseColor; };

  const auto embedded = load(webp + "1}}", "extensionsRequired");
  CHECK(embedded.warnings.empty());
  REQUIRE(base(embedded));
  CHECK(base(embedded)->embeddedIndex == 0);
  CHECK(embedded.embedded.at(0).hintExt == "webp");

  CHECK(base(load(webp + "2}}"))->externalPath == "a.webp");
  const auto both = load(R"("source":0,)" + webp + "2}}");
  CHECK(base(both)->externalPath == "a.png");
  CHECK(both.warnings.empty());
  for (const char *bad : {"3}}", "-1}}", "\"1\"}}", "1e99}}"}) {
    const auto s = load(webp + bad);
    CHECK_FALSE(base(s));
    CHECK(s.warnings.size() == 1);
  }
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
      if (w.message.find(ext) != std::string::npos) return true;
    return false;
  };
  CHECK(warned("KHR_materials_sheen"));
  CHECK(warned("KHR_materials_volume"));
  CHECK_FALSE(warned("KHR_materials_transmission"));
}

TEST_CASE("cgltf: the images of a dropped clearcoat are named") {
  Buffer b;
  const auto load = [&](const std::string &name, const std::string &factor) {
    return imp::CgltfSource{}.load(write(name, triangleGltf(
        b, ",\"material\":0",
        ",\"images\":[{\"uri\":\"coat.png\"},{\"uri\":\"data:image/png;base64,AA==\",\"name\":\"bumps\"}],"
        "\"textures\":[{\"source\":0},{\"source\":1}],\"extensionsUsed\":[\"KHR_materials_clearcoat\"],"
        "\"materials\":[{\"name\":\"Car\",\"extensions\":{\"KHR_materials_clearcoat\":{\"clearcoatFactor\":" + factor +
        ",\"clearcoatTexture\":{\"index\":0},\"clearcoatRoughnessTexture\":{\"index\":0},"
        "\"clearcoatNormalTexture\":{\"index\":1}}}}]")));
  };
  const imp::ImportScene s = load("coat.gltf", "1");
  const auto named = [](const imp::ImportScene &scene) {
    imp::EmitReport report;
    (void)imp::emitDocument(scene, {}, &report);
    return std::count_if(report.warnings.begin(), report.warnings.end(), [](const auto &w) {
      return w.message.starts_with("material Car: clearcoat images 'coat.png', 'bumps' dropped") &&
             w.content == imp::ImportWarning::Content::Texture;
    });
  };
  CHECK(named(s) == 1);
  CHECK(named(load("no_coat.gltf", "0")) == 0);
}

TEST_CASE("cgltf: KHR_materials_specular is read, and its loss in X3D reported") {
  Buffer b;
  const auto load = [&](const std::string &specular, const char *metallic = "0") {
    return imp::CgltfSource{}.load(write("specular.gltf", triangleGltf(
        b, ",\"material\":0",
        R"(,"images":[{"uri":"shine.png"}],"textures":[{"source":0}],"extensionsUsed":["KHR_materials_specular"],)"
        R"("extensionsRequired":["KHR_materials_specular"],"materials":[{"name":"Silk","pbrMetallicRoughness":{"metallicFactor":)" +
        std::string(metallic) + R"(},"extensions":{"KHR_materials_specular":{)" + specular + "}}}]")));
  };
  const auto lost = [](const imp::ImportScene &scene) {
    CHECK(scene.warnings.empty());
    imp::EmitReport report;
    (void)imp::emitDocument(scene, {}, &report);
    std::string all;
    for (const auto &w : report.warnings) all += w.message + "\n";
    return all;
  };
  const auto s = load(R"("specularFactor":0.5,"specularColorFactor":[1,0.25,0])");
  CHECK(s.materials.at(0).specularWeight == 0.5f);
  CHECK(s.materials.at(0).specularTint.y == 0.25f);
  CHECK(lost(s).starts_with("specular strength and colour dropped"));
  CHECK(lost(load("")).empty()); // the defaults are what X3D has
  CHECK(lost(load(R"("specularFactor":0)", "1")).empty()); // metal
  CHECK(lost(load(R"("specularTexture":{"index":0})")).find("material Silk: specular image 'shine.png' dropped") !=
        std::string::npos);
}

TEST_CASE("cgltf: a required material extension imports with a warning") {
  Buffer b;
  const imp::ImportScene s = imp::CgltfSource{}.load(write("sheen_required.gltf", triangleGltf(
      b, "", ",\"extensionsUsed\":[\"KHR_materials_sheen\"],\"extensionsRequired\":[\"KHR_materials_sheen\"]")));
  CHECK(s.meshes.size() == 1);
  REQUIRE(s.warnings.size() == 1);
  CHECK(s.warnings[0].message.find("KHR_materials_sheen") != std::string::npos);
}

TEST_CASE("cgltf: a transmission texture leaves the material opaque, a volume is read in world metres") {
  Buffer b;
  const std::string json = triangleGltf(
      b, ",\"material\":0",
      ",\"images\":[{\"uri\":\"t.png\"}],\"textures\":[{\"source\":0}],\"materials\":[{\"extensions\":{"
      "\"KHR_materials_transmission\":{\"transmissionFactor\":1},"
      "\"KHR_materials_volume\":{\"thicknessFactor\":2,\"attenuationDistance\":0.5,"
      "\"attenuationColor\":[0.25,0.5,1]}}},{\"extensions\":{\"KHR_materials_transmission\":{"
      "\"transmissionFactor\":1,\"transmissionTexture\":{\"index\":0}}}}]");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("volume.gltf", json));
  REQUIRE(s.materials.size() == 2);
  CHECK(s.materials[0].transmission == 1.0f);
  CHECK(s.materials[0].thickness == doctest::Approx(2.0f));
  CHECK(s.materials[0].attenuationDistance == 0.5f);
  CHECK(s.materials[0].attenuationColor.x == 0.25f);
  CHECK(s.materials[1].transmission == 0.0f);
}

TEST_CASE("cgltf: a primitive without a material or normals gets glTF's defaults") {
  Buffer b;
  const imp::ImportScene s = imp::CgltfSource{}.load(write("defaults.gltf", triangleGltf(b, "", "")));
  REQUIRE(s.meshes.size() == 1);
  CHECK(s.meshes[0].flatNormals == s.meshes[0].normals.empty());
  REQUIRE(s.materials.size() == 1);
  CHECK(s.meshes[0].materialIndex == 0);
  REQUIRE(s.materials[0].pbr.has_value());
  CHECK(s.materials[0].pbr->metallic == 1.0f);
  CHECK(s.materials[0].pbr->roughness == 1.0f);
}

TEST_CASE("cgltf: KHR_node_visibility and its animation are read") {
  Buffer b;
  const std::size_t t = b.floats({0, 1});
  const std::size_t v = b.bytes.size();
  b.bytes.insert(b.bytes.end(), {1, 0, 0, 0});
  std::string json = triangleGltf(
      b, "",
      ",\"extensionsUsed\":[\"KHR_node_visibility\",\"KHR_animation_pointer\"],"
      "\"extensionsRequired\":[\"KHR_node_visibility\"],"
      "\"animations\":[{\"samplers\":[{\"input\":3,\"output\":4,\"interpolation\":\"STEP\"}],"
      "\"channels\":[{\"sampler\":0,\"target\":{\"path\":\"pointer\",\"extensions\":{\"KHR_animation_pointer\":"
      "{\"pointer\":\"/nodes/0/extensions/KHR_node_visibility/visible\"}}}}]}]",
      ",{\"bufferView\":3,\"componentType\":5126,\"count\":2,\"type\":\"SCALAR\",\"min\":[0],\"max\":[1]},"
      "{\"bufferView\":4,\"componentType\":5121,\"count\":2,\"type\":\"SCALAR\"}",
      ",{\"buffer\":0,\"byteOffset\":" + std::to_string(t) + ",\"byteLength\":8},{\"buffer\":0,\"byteOffset\":" +
          std::to_string(v) + ",\"byteLength\":4}");
  const auto node = json.find("{\"mesh\":0");
  REQUIRE(node != std::string::npos);
  json.insert(node + 1, "\"extensions\":{\"KHR_node_visibility\":{\"visible\":false}},");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("visibility.gltf", json));
  CHECK_FALSE(s.nodes[0].visible);
  REQUIRE(s.animations.size() == 1);
  REQUIRE(s.animations[0].channels.size() == 1);
  CHECK(s.animations[0].channels[0].path == imp::AnimationChannel::Path::Visibility);
  CHECK(s.animations[0].channels[0].values == std::vector<float>{1, 0});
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

namespace {
/// What an import took from the extras.x3d of extras_unversioned.glb or a copy of it.
struct ExtrasRead {
  bool background, fog, localFog, humanoid;
  std::size_t warnings;
  friend bool operator==(const ExtrasRead &, const ExtrasRead &) = default;
};

ExtrasRead extrasRead(const std::string &path) {
  const auto result = sdk::importFile(path);
  const auto &s = result.scene;
  CHECK(s.meshes.size() == 2); // the meshes do not depend on the extras
  REQUIRE(s.skins.size() == 1);
  CHECK((s.fog && s.fog->visibilityRange == 40) == s.fog.has_value());
  return {s.background.has_value(), s.fog.has_value(),
          std::any_of(s.nodes.begin(), s.nodes.end(), [](const auto &n) { return !n.localFogs.empty(); }),
          s.skins[0].hanim && s.skins[0].hanim->name == "Actor",
          static_cast<std::size_t>(std::count_if(s.warnings.begin(), s.warnings.end(), [](const auto &w) {
            return w.message.find("extras.x3d declare a format other than 1") != std::string::npos;
          }))};
}
} // namespace

// The fixture is a GLB that `x3d extract` wrote before extras.x3d had a format.
TEST_CASE("cgltf: a GLB from before the extras format imports whole, and a format it does not know is left out") {
  const std::string old = std::string(X3D_IMPORT_FIXTURES) + "/extras_unversioned.glb";
  const ExtrasRead whole{true, true, true, true, 0};
  CHECK(extrasRead(old) == whole);

  std::ifstream in(old, std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(in)), {});
  CHECK(bytes.find("\"format\"") == std::string::npos);

  // Today's export of the same scene, with the format it declares replaced. The
  // lengths in the GLB stay right because every replacement is as long as the 1.
  auto session = sdk::RuntimeSession::create(sdk::importFile(old).document);
  auto &ex = session->extractor();
  const std::string glb = sdk::writeGlb(ex, ex.fullSnapshot().added);
  const std::string key = "\"extras\":{\"x3d\":{\"format\":";
  auto declaring = [&](char format) {
    std::string copy = glb;
    std::size_t objects = 0;
    for (auto at = copy.find(key); at != std::string::npos; at = copy.find(key, at + 1), ++objects)
      copy[at + key.size()] = format;
    CHECK(objects == 3); // the scene, the LocalFog's group and the humanoid's frame
    return write(std::string("format_") + format + ".glb", copy);
  };
  CHECK(extrasRead(declaring('1')) == whole);
  for (const char format : {'0', '2'}) {
    CAPTURE(format);
    CHECK(extrasRead(declaring(format)) == ExtrasRead{false, false, false, false, 1});
  }
}

TEST_CASE("cgltf: a format that is no number is not format 1") {
  for (const char *format : {"\"1\"", "true", "null", "1.5", "[1]", "{}"}) {
    CAPTURE(format);
    const auto result = sdk::importFile(write("format.gltf", std::string(R"({"asset":{"version":"2.0"},
      "scenes":[{"extras":{"x3d":{"format":)") + format + R"(,"fog":{"visibilityRange":10}}}}]})"));
    CHECK_FALSE(result.scene.fog);
    CHECK(result.scene.warnings.size() == 1);
  }
}

TEST_CASE("cgltf: only a complete HAnim marker folds palette entry zero") {
  std::string fields = R"("name":"Actor","loa":4,"version":"2.0","jointNames":{"1":"knee/left"})";
  std::string configuration = "BASIC";
  bool marked = false;
  SUBCASE("older extras without optional identity fields") { marked = true; }
  SUBCASE("the highest LOA requires X3D 4.1") {
    fields.replace(fields.find("4"), 1, "5");
    marked = true;
  }
  SUBCASE("a named configuration keeps its binding fields") {
    fields += R"(,"skeletalConfiguration":"Capture")";
    marked = true;
    configuration = "Capture";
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
  // A marked joint bound without a transform needs no binding fields.
  CHECK(h->getSkeletalConfiguration() == (marked ? configuration : "CUSTOM"));
  CHECK(h->getJointBindingPositions().empty() == (marked && configuration == "BASIC"));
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

TEST_CASE("cgltf: TANGENT directions and handedness survive GLB and X3D reload") {
  auto source = sdk::RuntimeSession::create(sdk::parseDocument(R"(<X3D profile='Full' version='4.1'><Scene>
    <Shape><IndexedTriangleSet index='0 1 2'>
      <Coordinate point='0 0 0  1 0 0  0 1 0'/>
      <Normal vector='0 0 1  0 0 1  0 0 1'/>
      <Tangent vector='1 0 0 1  0 1 0 -1  -1 0 0 1'/>
    </IndexedTriangleSet></Shape></Scene></X3D>)", sdk::Encoding::XML));
  auto &ex = source->extractor();
  const auto glb = sdk::writeGlb(ex, ex.fullSnapshot().added);
  const auto out = imp::importGltf({reinterpret_cast<const std::uint8_t *>(glb.data()), glb.size()},
                                   "tangent.glb", "", {});
  CHECK(out.document.version == "4.1");
  const auto xml = sdk::XmlWriter{}.writeDocument(out.document);
  auto reloaded = sdk::RuntimeSession::create(sdk::parseDocument(xml, sdk::Encoding::XML));
  auto &back = reloaded->extractor();
  const auto frame = back.fullSnapshot();
  REQUIRE(frame.added.size() == 1);
  const auto &mesh = *back.item(frame.added.front()).mesh;
  REQUIRE(mesh.hasTangents);
  CHECK(mesh.tangents == std::vector<x3d::core::SFVec4f>{{1, 0, 0, 1}, {0, 1, 0, -1}, {-1, 0, 0, 1}});
}

TEST_CASE("cgltf: unsupported TANGENT is reported without discarding geometry") {
  Buffer b;
  std::string json;
  SUBCASE("VEC3 instead of VEC4") {
    json = triangleGltf(b, "", "");
    json.insert(json.find("\"POSITION\":0"), "\"TANGENT\":0,\"NORMAL\":0,");
  }
  SUBCASE("VEC4 without a normal") {
    b.floats({1, 0, 0, 1, 0, 1, 0, -1, -1, 0, 0, 1});
    json = tangentGltf(b, 5126, false);
  }
  SUBCASE("non-triangle topology") {
    b.floats({1, 0, 0, 1, 0, 1, 0, -1, -1, 0, 0, 1});
    json = tangentGltf(b, 5126, true, 0);
  }
  const auto out = imp::importFile(write("bad-tangent.gltf", json));
  CHECK(out.report.emit.shapes == 1);
  CHECK(out.document.version == "4.0");
  CHECK(std::any_of(out.report.warnings.begin(), out.report.warnings.end(),
                    [](const auto &w) { return w.message.find("TANGENT") != std::string::npos; }));
}

TEST_CASE("cgltf: one bad TANGENT drops the whole stream but preserves the triangle") {
  float y = 1, w = -1;
  SUBCASE("out of range") { y = 2; }
  SUBCASE("not finite") { y = std::numeric_limits<float>::quiet_NaN(); }
  SUBCASE("zero direction") { y = 0; }
  SUBCASE("invalid handedness") { w = 0; }
  Buffer b;
  b.floats({1, 0, 0, 1, 0, y, 0, w, -1, 0, 0, 1});
  const auto out = imp::importFile(write("bad-vector.gltf", tangentGltf(b, 5126)));
  CHECK(out.report.emit.shapes == 1);
  CHECK(out.document.version == "4.0");
  CHECK(sdk::XmlWriter{}.writeDocument(out.document).find("<Tangent") == std::string::npos);
  CHECK(std::any_of(out.report.emit.warnings.begin(), out.report.emit.warnings.end(),
                    [](const auto &s) { return s.message.find("tangent") != std::string::npos; }));
}

TEST_CASE("cgltf: a TANGENT component just above 1 from float rounding is clamped") {
  Buffer b;
  b.floats({std::nextafter(1.0f, 2.0f), 0, 0, 1, 0, -1.0004f, 0, -1, -1, 0, 0, 1});
  auto out = imp::importFile(write("rounded.gltf", tangentGltf(b, 5126)));
  CHECK(out.report.emit.warnings.empty());
  auto reloaded = sdk::RuntimeSession::create(std::move(out.document));
  auto &ex = reloaded->extractor();
  const auto frame = ex.fullSnapshot();
  REQUIRE(frame.added.size() == 1);
  const auto &mesh = *ex.item(frame.added.front()).mesh;
  CHECK(mesh.tangents == std::vector<x3d::core::SFVec4f>{{1, 0, 0, 1}, {0, -1, 0, -1}, {-1, 0, 0, 1}});
}

TEST_CASE("import: allWarnings holds the backend's, the emitter's and the textures' warnings") {
  imp::ImportReport report;
  report.warnings = {{imp::ImportWarning::Content::File, imp::ImportWarning::Effect::Dropped, "backend"}};
  report.emit.warnings = {{imp::ImportWarning::Content::Light, imp::ImportWarning::Effect::Approximated, "emitter", 3}};
  report.textures.missing = {"gone.png"};
  report.textures.unpacked = {"a", "b"};
  const auto all = report.allWarnings();
  REQUIRE(all.size() == 4);
  CHECK(all[0].message == "backend");
  CHECK(all[1].message == "emitter");
  CHECK(all[2].message == "texture not found: gone.png");
  CHECK(all[3].message.starts_with("2 textures are used as they are"));
  CHECK(std::string(imp::contentName(all[2].content)) == "texture");
  CHECK(std::string(imp::effectName(all[2].effect)) == "dropped");
  CHECK(all[3].effect == imp::ImportWarning::Effect::Approximated);
  CHECK(all[3].count == 2);
}

TEST_CASE("cgltf: normalized signed TANGENT includes the most negative integer") {
  Buffer b;
  int component = 5120;
  SUBCASE("signed byte") { b.bytes = {128, 0, 0, 128, 0, 127, 0, 127, 127, 0, 0, 127}; }
  SUBCASE("signed short") {
    component = 5122;
    b.shorts({32768, 0, 0, 32768, 0, 32767, 0, 32767, 32767, 0, 0, 32767});
  }
  auto out = imp::importFile(write("quantized.gltf", tangentGltf(b, component)));
  CHECK(out.document.version == "4.1");
  auto reloaded = sdk::RuntimeSession::create(std::move(out.document));
  auto &ex = reloaded->extractor();
  const auto frame = ex.fullSnapshot();
  REQUIRE(frame.added.size() == 1);
  const auto &mesh = *ex.item(frame.added.front()).mesh;
  CHECK(mesh.tangents == std::vector<x3d::core::SFVec4f>{{-1, 0, 0, -1}, {0, 1, 0, 1}, {1, 0, 0, 1}});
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
    if (w.message.find("TEXCOORD_2000000000") != std::string::npos || w.message.find("texCoord 2000000000") != std::string::npos)
      ++reported;
  CHECK(reported == 2);
}

TEST_CASE("cgltf: a model opens only files in its directory tree") {
  // The parent directory's file would be readable; its bytes must not become vertices.
  const auto model = [](const std::string &uri) {
    return R"({"asset":{"version":"2.0"},"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],
      "meshes":[{"primitives":[{"mode":0,"attributes":{"POSITION":0}}]}],
      "accessors":[{"bufferView":0,"componentType":5126,"type":"VEC3","count":1}],
      "bufferViews":[{"buffer":0,"byteLength":12}],"buffers":[{"byteLength":12,"uri":")" + uri + R"("}]})";
  };
  const fs::path dir = fs::path(write("outside.bin", std::string(12, 'S'))).parent_path() / "confined";
  fs::create_directories(dir / "data");
  std::ofstream(dir / "data" / "inside.bin") << std::string(12, 'S');
  const auto load = [&](const std::string &uri) {
    std::ofstream(dir / "model.gltf") << model(uri);
    return imp::CgltfSource{}.load((dir / "model.gltf").string());
  };
  CHECK(load("data/inside.bin").meshes.at(0).positions.size() == 1);
  CHECK_THROWS_AS(load("../outside.bin"), std::runtime_error);
  CHECK_THROWS_AS(load("%2e%2e/outside.bin"), std::runtime_error);
  CHECK_THROWS_AS(load("data"), std::runtime_error); // not a regular file
}

TEST_CASE("cgltf: nesting, node depth and shared data are bounded") {
  const std::string deep(200000, '[');
  CHECK_THROWS_AS(imp::CgltfSource{}.load(write("deep.gltf", R"({"asset":{"version":"2.0"},"extras":)" +
                                                    deep + std::string(deep.size(), ']') + "}")),
                  std::runtime_error);

  std::string nodes = "{}";
  for (int i = 0; i < 100000; ++i) nodes += R"(,{"children":[)" + std::to_string(i) + "]}";
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(write("chain.gltf", R"({"asset":{"version":"2.0"},"nodes":[)" +
                                                         nodes + "]}")),
                       doctest::Contains("node hierarchy is too deep"), std::runtime_error);

  // 20,000 instances would each hold a copy of the node's 1 MB name.
  const std::string instances = R"({"asset":{"version":"2.0"},"extensionsUsed":["EXT_mesh_gpu_instancing"],
    "scenes":[{"nodes":[0]}],"meshes":[{"primitives":[{"mode":0,"attributes":{"POSITION":0}}]}],
    "accessors":[{"componentType":5126,"type":"VEC3","count":20000}],
    "nodes":[{"mesh":0,"name":")" + std::string(1 << 20, 'n') +
    R"(","extensions":{"EXT_mesh_gpu_instancing":{"attributes":{"TRANSLATION":0}}}}]})";
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(write("instances.gltf", instances)),
                       doctest::Contains("import budget"), std::runtime_error);
}

TEST_CASE("cgltf: the copyright notice becomes a rights meta") {
  Buffer b;
  std::string json = triangleGltf(b, "", "");
  const std::string version = "\"version\":\"2.0\"";
  REQUIRE(json.find(version) != std::string::npos);
  json.replace(json.find(version), version.size(), version + ",\"copyright\":\"\\u00a9 \\\"A\\\" & Co\"");
  const imp::ImportScene s = imp::CgltfSource{}.load(write("copyright.gltf", json));
  CHECK(s.copyright == "\xC2\xA9 \"A\" & Co");
  const auto document = imp::emitDocument(s);
  REQUIRE(document.head.meta.size() == 1);
  CHECK(document.head.meta[0].name == "rights");
  CHECK(document.head.meta[0].content == s.copyright);
}

TEST_CASE("cgltf: the variants and materials left out are named") {
  Buffer b;
  const imp::ImportScene s = imp::CgltfSource{}.load(write("variants.gltf", triangleGltf(
      b, ",\"material\":0,\"extensions\":{\"KHR_materials_variants\":{\"mappings\":["
         "{\"material\":0,\"variants\":[0]},{\"material\":1,\"variants\":[1]}]}}",
      ",\"extensionsUsed\":[\"KHR_materials_variants\"],"
      "\"extensions\":{\"KHR_materials_variants\":{\"variants\":[{\"name\":\"beach\"},{\"name\":\"street\"}]}},"
      "\"materials\":[{\"name\":\"sand\"},{\"name\":\"asphalt\"}]")));
  REQUIRE(s.warnings.size() == 1);
  CHECK(s.warnings[0].message.find("beach, street") != std::string::npos);
  CHECK(s.warnings[0].message.find("materials left out: asphalt") != std::string::npos);
}
