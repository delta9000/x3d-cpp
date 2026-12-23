#include "AssetImport.hpp"
#include "RoundTripOracle.hpp"
#include "gltf/CgltfSource.hpp"
#include "ResourceBudget.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <string>

namespace {
namespace imp = x3d::runtime::importer;
namespace fs = std::filesystem;
namespace sdk = x3d::sdk;

const fs::path fixtures = fs::path(X3D_IMPORT_FIXTURES) / "draco";

#ifdef X3D_HAVE_DRACO
std::string contents(const fs::path &path) {
  std::ifstream input(path, std::ios::binary);
  REQUIRE(input.is_open());
  return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}

void replaceOnce(std::string &s, std::string_view from, std::string_view to) {
  const auto pos = s.find(from);
  REQUIRE(pos != std::string::npos);
  s.replace(pos, from.size(), to);
}

std::string tempModel(const std::string &json, const std::string &bytes) {
  const auto dir = fs::temp_directory_path() / "x3d-import-draco";
  fs::create_directories(dir);
  std::ofstream(dir / "Box.bin", std::ios::binary) << bytes;
  std::ofstream(dir / "input.gltf") << json;
  return (dir / "input.gltf").string();
}

std::string xml(const imp::ImportScene &scene) {
  return sdk::XmlWriter{}.writeDocument(imp::emitDocument(scene));
}

bool sameCorner(const imp::ImportMesh &a, std::size_t i, const imp::ImportMesh &b, std::size_t j,
                float positionTolerance) {
  const auto close = [](imp::Vec3 p, imp::Vec3 q, float tol) {
    return std::abs(p.x - q.x) <= tol && std::abs(p.y - q.y) <= tol && std::abs(p.z - q.z) <= tol;
  };
  if (!close(a.positions.at(i), b.positions.at(j), positionTolerance) ||
      !close(a.normals.at(i), b.normals.at(j), 0.02f)) return false;
  for (std::size_t set = 0; set < a.uvSets.size(); ++set) {
    const auto u = a.uvSets[set].at(i), v = b.uvSets.at(set).at(j);
    if (std::abs(u.x - v.x) > 0.001f || std::abs(u.y - v.y) > 0.001f) return false;
  }
  if (!a.influences.empty()) {
    const auto &p = a.influences.at(i), &q = b.influences.at(j);
    if (p.size() != q.size()) return false;
    for (std::size_t k = 0; k < p.size(); ++k)
      if (p[k].first != q[k].first || std::abs(p[k].second - q[k].second) > 0.001f) return false;
  }
  return true;
}

void checkCorners(const imp::ImportMesh &a, const imp::ImportMesh &b, float tolerance) {
  REQUIRE(a.indices.size() == b.indices.size());
  REQUIRE(a.uvSets.size() == b.uvSets.size());
  REQUIRE(a.influences.empty() == b.influences.empty());
  std::vector<bool> used(b.indices.size() / 3);
  for (std::size_t i = 0; i < a.indices.size(); i += 3) {
    bool found = false;
    for (std::size_t j = 0; !found && j < b.indices.size(); j += 3) {
      if (used[j / 3]) continue;
      for (std::size_t r = 0; !found && r < 3; ++r) {
        bool match = true;
        for (std::size_t k = 0; match && k < 3; ++k)
          match = sameCorner(a, a.indices[i + k], b, b.indices[j + (k + r) % 3], tolerance);
        if (match) used[j / 3] = found = true;
      }
    }
    REQUIRE(found);
  }
}

TEST_CASE("Draco: Khronos models preserve oriented surfaces, attributes and animated X3D geometry") {
  for (const auto &model : std::vector<std::pair<std::string, float>>{
           {"Box", 0.0005f}, {"Avocado", 0.00004f}, {"RiggedSimple", 0.005f}}) {
    const std::string &name = model.first; // not a structured binding: clang 14 cannot capture them
    const float tol = model.second;
    CAPTURE(name);
    const auto load = [&](const char *variant) {
      return imp::CgltfSource{}.load((fixtures / name / variant / (name + ".gltf")).string());
    };
    const auto reference = load("glTF"), decoded = load("glTF-Draco");
    REQUIRE(reference.meshes.size() == 1);
    REQUIRE(decoded.meshes.size() == 1);
    checkCorners(reference.meshes[0], decoded.meshes[0], tol);
    imp::TexturePlan textures;
    if (name == "Avocado") {
      const auto &a = reference.materials.at(0).textures, &b = decoded.materials.at(0).textures;
      for (const auto slot : {&imp::TextureSlots::baseColor, &imp::TextureSlots::normal,
                              &imp::TextureSlots::metallicRoughness}) {
        REQUIRE((a.*slot).has_value());
        REQUIRE((b.*slot).has_value());
        const auto uri = imp::textureKey(*(a.*slot));
        REQUIRE_FALSE(uri.empty());
        CHECK(imp::textureKey(*(b.*slot)) == uri);
        textures.urlByKey[uri] = uri;
      }
    }
    if (name == "RiggedSimple") {
      REQUIRE_FALSE(decoded.skins.empty());
      REQUIRE_FALSE(decoded.animations.empty());
      REQUIRE_FALSE(decoded.meshes[0].influences.empty());
    }
    imp::EmitOptions opts;
    opts.textures = &textures;
    auto expected = sdk::RuntimeSession::create(imp::emitDocument(reference, opts));
    auto actual = sdk::RuntimeSession::create(imp::emitDocument(decoded, opts));
    for (double t : {0.0, 0.5, 1.0}) {
      expected->tick(t);
      actual->tick(t);
      const auto frame = roundtrip::frameOf(*expected);
      REQUIRE_FALSE(frame.tris.empty());
      roundtrip::checkSameTriangles(frame, roundtrip::frameOf(*actual), 2 * tol);
    }
  }
}

TEST_CASE("Draco: renumbering Khronos Box POSITION to raw ID 7 preserves the entire X3D document") {
  const auto base = fixtures / "Box/glTF-Draco";
  const auto original = imp::CgltfSource{}.load((base / "Box.gltf").string());
  auto json = contents(base / "Box.gltf"), bytes = contents(base / "Box.bin");
  replaceOnce(json, "\"POSITION\": 1", "\"POSITION\": 7");
  REQUIRE(bytes.at(43) == 1); // Unique ID of the POSITION in the Draco attribute descriptor.
  bytes[43] = 7;
  CHECK(xml(imp::CgltfSource{}.load(tempModel(json, bytes))) == xml(original));
}

TEST_CASE("Draco: invalid payloads, IDs, counts and budgets are import errors") {
  const auto base = fixtures / "Box/glTF-Draco";
  auto json = contents(base / "Box.gltf"), bytes = contents(base / "Box.bin");
  SUBCASE("truncated attribute stream") { replaceOnce(json, "\"byteLength\": 118", "\"byteLength\": 80"); }
  SUBCASE("corrupted magic") { bytes[0] = 0; }
  SUBCASE("unknown mapped attribute") { replaceOnce(json, "\"POSITION\": 1", "\"POSITION\": 7"); }
  SUBCASE("out of range raw ID") { replaceOnce(json, "\"POSITION\": 1", "\"POSITION\": 4294967296"); }
  SUBCASE("unbacked accessor size") { replaceOnce(json, "\"count\": 24", "\"count\": 999999999"); }
  SUBCASE("wrong face count") { replaceOnce(json, "\"count\": 36", "\"count\": 33"); }
  SUBCASE("file vertex limit") { bytes[12] = 100; }
  SUBCASE("parse field limit") {
    x3d::parse_meter::Meter meter{};
    meter.limits.maxFieldElements = 23;
    auto *previous = x3d::parse_meter::active();
    struct Restore {
      x3d::parse_meter::Meter *previous;
      ~Restore() { x3d::parse_meter::active() = previous; }
    } restore{previous};
    x3d::parse_meter::active() = &meter;
    CHECK_THROWS_AS(imp::CgltfSource{}.load(tempModel(json, bytes)), x3d::ParseResourceLimitError);
    return;
  }
  CHECK_THROWS_AS(imp::CgltfSource{}.load(tempModel(json, bytes)), std::runtime_error);
}

TEST_CASE("Draco: a coloured point cloud imports like its uncompressed points") {
  const auto bytes = contents(fixtures / "points.drc");
  const auto wrap = [](std::string views, std::string ext, std::string pos, std::string col, std::size_t n) {
    return R"({"asset":{"version":"2.0"},"buffers":[{"uri":"Box.bin","byteLength":)" + std::to_string(n) +
        R"(}],"bufferViews":[)" + views + R"(],"accessors":[{)" + pos +
        R"("componentType":5126,"type":"VEC3","count":3},{)" + col +
        R"("componentType":5121,"type":"VEC4","count":3,"normalized":true}],"meshes":[{"primitives":[{)" +
        ext + R"("mode":0,"attributes":{"POSITION":0,"COLOR_0":1}}]}],"nodes":[{"mesh":0}],"scenes":[{"nodes":[0]}]})";
  };
  const auto compressed = wrap(R"({"buffer":0,"byteLength":)" + std::to_string(bytes.size()) + "}",
      R"("extensions":{"KHR_draco_mesh_compression":{"bufferView":0,"attributes":{"POSITION":0,"COLOR_0":9}}},)",
      "", "", bytes.size());
  const auto result = imp::CgltfSource{}.load(tempModel(compressed, bytes));
  const auto raw = bytes.substr(bytes.size() - 48); // Sequential float XYZ and byte RGBA.
  const auto plain = wrap(R"({"buffer":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":12})",
      "", R"("bufferView":0,)", R"("bufferView":1,)", raw.size());
  REQUIRE(result.meshes.at(0).colors.size() == 3);
  CHECK(result.meshes[0].colors[1].w == doctest::Approx(127.0 / 255));
  CHECK(xml(result) == xml(imp::CgltfSource{}.load(tempModel(plain, raw))));
}
#else
TEST_CASE("Draco: the disabled backend reports the extension on Khronos Box") {
  const auto path = fixtures / "Box/glTF-Draco/Box.gltf";
  CHECK_THROWS_WITH_AS(imp::CgltfSource{}.load(path.string()), doctest::Contains("KHR_draco_mesh_compression"),
                       std::runtime_error);
}
#endif
} // namespace
