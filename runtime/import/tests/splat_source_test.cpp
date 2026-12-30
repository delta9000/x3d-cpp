// splat_source_test.cpp — .ply and .spz splat captures. The fixtures come from
// other encoders (fixtures/splats/gen_splat_fixtures.cpp) and hold the same 24
// splats; every reading is compared with their source values.
#include "AssetImport.hpp"
#include "ImportInlineResolver.hpp"
#include "splats/SplatSource.hpp"

#include "geometry/Splats.hpp"
#include "x3d/nodes/GaussianSplats.hpp"

#include "doctest/doctest.h"

#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <string>
#include <vector>

namespace fs = std::filesystem;
namespace imp = x3d::runtime::importer;
namespace ex = x3d::runtime::extract;
using x3d::core::SFVec3f;

namespace {

using Bytes = std::vector<std::uint8_t>;

const fs::path kDir = fs::path(X3D_IMPORT_FIXTURES) / "splats";

Bytes read(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  REQUIRE(in);
  return {std::istreambuf_iterator<char>(in), {}};
}
Bytes rawBytes(const std::string &s) { return {s.begin(), s.end()}; }
std::string le(std::uint32_t v) {
  std::string s;
  for (int i = 0; i < 4; ++i) s += static_cast<char>(v >> 8 * i & 255);
  return s;
}
std::string le(float v) { return le(std::bit_cast<std::uint32_t>(v)); }

struct Truth {
  static constexpr std::size_t n = 24;
  std::vector<float> f = std::vector<float>(n * 59);
  Truth() {
    const Bytes b = read(kDir / "truth.f32");
    REQUIRE(b.size() == f.size() * 4);
    std::memcpy(f.data(), b.data(), b.size());
  }
  SFVec3f vec(std::size_t column, std::size_t i) const {
    return {f[column + i], f[column + i + 1], f[column + i + 2]};
  }
  SFVec3f centre(std::size_t i) const { return vec(0, i * 3); }
  SFVec3f scale(std::size_t i) const {
    const SFVec3f s = vec(n * 3, i * 3);
    return {std::exp(s.x), std::exp(s.y), std::exp(s.z)};
  }
  ex::SplatData splat(std::size_t i, int degree) const {
    const float *q = &f[n * 6 + i * 4];
    ex::SplatData s;
    s.scales = {scale(i)};
    s.rotations = {{q[0], q[1], q[2], q[3]}};
    s.opacities = {1 / (1 + std::exp(-f[n * 10 + i]))};
    s.shDegree = degree;
    s.sh = {vec(n * 11, i * 3)};
    for (std::size_t k = 0; k + 1 < s.coefficientsPerSplat(); ++k) s.sh.push_back(vec(n * 14, (i * 15 + k) * 3));
    return s;
  }
};

ex::SplatData splatOf(const imp::ImportMesh &m, std::size_t i) {
  const imp::ImportSplats &in = *m.splats;
  ex::SplatData s;
  s.scales = {{in.scales[i].x, in.scales[i].y, in.scales[i].z}};
  s.rotations = {{in.rotations[i].x, in.rotations[i].y, in.rotations[i].z, in.rotations[i].w}};
  s.opacities = {in.opacities[i]};
  s.shDegree = in.sh.size() == 16 ? 3 : in.sh.size() == 9 ? 2 : in.sh.size() == 4 ? 1 : 0;
  for (const auto &c : in.sh) s.sh.push_back({c[i].x, c[i].y, c[i].z});
  return s;
}

float gap(const SFVec3f &a, const SFVec3f &b) {
  return std::max({std::abs(a.x - b.x), std::abs(a.y - b.y), std::abs(a.z - b.z)});
}

/// What the file quantises to.
struct Tolerance {
  float centre, scale, covariance, opacity, color;
};

/// Compares a scene with the source splats as a renderer sees them: centre,
/// covariance and view-dependent colour, all in X3D axes. `flip` is applied to
/// the source. Splats pair up by nearest centre, since writers reorder them.
void compare(const imp::ImportScene &scene, int degree, const Tolerance &t, SFVec3f flip = {1, 1, 1}) {
  static const Truth truth;
  REQUIRE(scene.meshes.size() == 1);
  const imp::ImportMesh &m = scene.meshes[0];
  CHECK(m.topology == imp::ImportMesh::Topology::Points);
  REQUIRE(m.positions.size() == truth.n);
  REQUIRE(m.splats);
  REQUIRE(m.splats->sh.size() == static_cast<std::size_t>((degree + 1) * (degree + 1)));
  // Only a file whose stored up axis is Z has a turned node: a quarter turn about X.
  const bool turned = scene.nodes.at(0).trs && scene.nodes[0].trs->rotation.x != 0;
  if (turned) CHECK(scene.nodes[0].trs->rotation.x == doctest::Approx(-std::sqrt(0.5)));
  const auto world = [&](const SFVec3f &v) { return turned ? SFVec3f{v.x, v.z, -v.y} : v; };
  const auto local = [&](const SFVec3f &v) { return turned ? SFVec3f{v.x, -v.z, v.y} : v; };
  const auto mirror = [&](const SFVec3f &v) { return SFVec3f{v.x * flip.x, v.y * flip.y, v.z * flip.z}; };
  for (std::size_t i = 0; i < truth.n; ++i) {
    CAPTURE(i);
    std::size_t j = 0;
    float best = std::numeric_limits<float>::max();
    for (std::size_t k = 0; k < truth.n; ++k)
      if (const float d = gap(world({m.positions[k].x, m.positions[k].y, m.positions[k].z}), mirror(truth.centre(i)));
          d < best) {
        best = d;
        j = k;
      }
    CHECK(best <= t.centre);
    const ex::SplatData got = splatOf(m, j), want = truth.splat(i, degree);
    CHECK(std::abs(got.scales[0].x / want.scales[0].x - 1) <= t.scale);
    CHECK(std::abs(got.scales[0].y / want.scales[0].y - 1) <= t.scale);
    CHECK(std::abs(got.scales[0].z / want.scales[0].z - 1) <= t.scale);
    CHECK(std::abs(got.opacities[0] - want.opacities[0]) <= t.opacity);
    const auto spread = [](const std::array<float, 6> &c, const SFVec3f &d) {
      return c[0] * d.x * d.x + c[3] * d.y * d.y + c[5] * d.z * d.z +
             2 * (c[1] * d.x * d.y + c[2] * d.x * d.z + c[4] * d.y * d.z);
    };
    const auto a = ex::splatCovariance(got, 0), b = ex::splatCovariance(want, 0);
    const float size = b[0] + b[3] + b[5];
    for (const SFVec3f d : {SFVec3f{1, 0, 0}, {0, 1, 0}, {0, 0, 1}, {0.6f, 0.8f, 0}, {0, 0.6f, -0.8f},
                            {-0.48f, 0.6f, 0.64f}}) {
      CHECK(std::abs(spread(a, local(d)) - spread(b, mirror(d))) <= t.covariance * size);
      CHECK(gap(ex::splatColor(got, 0, local(d)), ex::splatColor(want, 0, mirror(d))) <= t.color);
    }
  }
}

imp::ImportScene load(const char *name) {
  return imp::SplatSource::loadMemory(read(kDir / name), name);
}

constexpr Tolerance kSpz{1.3e-4f, 0.032f, 0.07f, 0.0021f, 0.045f};

} // namespace

TEST_CASE("splats: 3DGS .ply") {
  const auto scene = load("degree3.ply");
  compare(scene, 3, {1e-6f, 1e-5f, 1e-5f, 1e-6f, 1e-5f});
  CHECK(scene.warnings.empty());
  CHECK(scene.meshes[0].name == "degree3");
}

TEST_CASE("splats: SuperSplat compressed .ply") {
  compare(load("degree3.compressed.ply"), 3, {5e-3f, 5e-3f, 0.02f, 0.0021f, 0.06f});
}

TEST_CASE("splats: every .spz version") {
  // Versions 1 and 2 keep x, y, z in 8 bits each, and w only through them.
  compare(load("v1_degree1.spz"), 1, {2e-3f, 0.032f, 0.1f, 0.0021f, 0.045f});
  compare(load("v2_degree1.spz"), 1, {kSpz.centre, 0.032f, 0.1f, 0.0021f, 0.045f});
  compare(load("v3_degree3.spz"), 3, kSpz);
  compare(load("v4_degree0.spz"), 0, kSpz);
  const auto four = load("v4_degree4.spz");
  compare(four, 3, kSpz);
  REQUIRE(four.warnings.size() == 1);
  CHECK(four.warnings[0].message.find("degree 4") != std::string::npos);
}

TEST_CASE("splats: the .spz axis extension") {
  // Stored right, front, up: turned by the node, since rotating coefficients
  // of degree 2 and 3 is not a change of signs.
  const auto scene = load("v4_rfu.spz");
  CHECK(scene.nodes[0].trs);
  compare(scene, 3, kSpz);
}

TEST_CASE("splats: a compressed .ply uses the bounds of each splat's chunk") {
  std::string ply = "ply\r\nformat binary_little_endian 1.0\r\nelement chunk 2\r\n";
  for (const char *axis : {"x", "y", "z", "scale_x", "scale_y", "scale_z"})
    ply += std::string("property float min_") + axis + "\r\nproperty float max_" + axis + "\r\n";
  ply += "element vertex 257\r\n";
  for (const char *word : {"position", "rotation", "scale", "color"})
    ply += std::string("property uint packed_") + word + "\r\n";
  ply += "end_header\r\n";
  for (const float x : {1.0f, 5.0f})
    for (int axis = 0; axis < 6; ++axis) ply += le(x) + le(x + 1);
  for (int i = 0; i < 257; ++i) ply += le(0u) + le(0x1FF7FDFFu) + le(0xFFFFFFFFu) + le(0xFF000080u);
  const auto scene = imp::SplatSource::loadMemory(rawBytes(ply), "two.ply");
  const auto &m = scene.meshes.at(0);
  REQUIRE(m.positions.size() == 257);
  CHECK(m.positions[255].x == 1);
  CHECK(m.positions[256].x == 5);
  CHECK(m.positions[256].y == -5); // COLMAP axes: Y and Z point the other way
  CHECK(m.splats->scales[255].z == doctest::Approx(std::exp(2.0f)));
  CHECK(m.splats->scales[256].z == doctest::Approx(std::exp(6.0f)));
  CHECK(m.splats->opacities[0] == doctest::Approx(128 / 255.0));
  CHECK(m.splats->sh[0][0].x == doctest::Approx(1.7724539)); // red 1
  CHECK(m.splats->sh[0][0].y == doctest::Approx(-1.7724539));
}

namespace {
const char *const k2dgs[] = {"x",       "y",       "z",     "f_dc_0", "f_dc_1", "f_dc_2", "opacity",
                             "scale_0", "scale_1", "rot_0", "rot_1",  "rot_2",  "rot_3"};
std::string plyHeader(const std::string &format, const std::string &count) {
  std::string s = "ply\nformat " + format + " 1.0\nelement vertex " + count + "\n";
  for (const char *p : k2dgs) s += std::string("property float ") + p + "\n";
  return s + "end_header\n";
}
std::string plyRow(float x) {
  std::string s;
  for (const float v : {x, 2.0f, 3.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 0.0f}) s += le(v);
  return s;
}
std::string errorOf(const Bytes &b, const char *name) {
  try {
    (void)imp::importSplats(b, name);
  } catch (const std::exception &e) {
    return e.what();
  }
  return "";
}
} // namespace

TEST_CASE("splats: flat splats, values that are not finite and damaged .ply files") {
  const float nan = std::numeric_limits<float>::quiet_NaN();
  const auto scene = imp::SplatSource::loadMemory(
      rawBytes(plyHeader("binary_little_endian", "3") + plyRow(1) + plyRow(nan) + plyRow(4)), "flat.ply");
  const auto &m = scene.meshes.at(0);
  REQUIRE(m.positions.size() == 2);
  CHECK(m.positions[1].x == 4);
  CHECK(m.splats->sh[0].size() == 2);
  CHECK(m.splats->scales[0].x == 1);
  CHECK(m.splats->scales[0].z == 0);
  CHECK(m.splats->rotations[0].w == 1); // normalised, and turned with the axes
  REQUIRE(scene.warnings.size() == 1);
  CHECK(scene.warnings[0].message.find("1 splats") == 0);

  const std::string row = plyRow(1);
  const auto fails = [&](const std::string &file, const char *why) {
    CAPTURE(file.substr(0, 80));
    CHECK(errorOf(rawBytes(file), "bad.ply").find(why) != std::string::npos);
  };
  fails(plyHeader("ascii", "1") + "1 2 3", "ascii");
  fails(plyHeader("binary_big_endian", "1") + row, "binary_big_endian");
  fails(plyHeader("binary_little_endian", "2") + row, "truncated");
  fails(plyHeader("binary_little_endian", "4000000000") + row, "truncated");
  fails(plyHeader("binary_little_endian", "99999999999999999999999") + row, "bad element count");
  fails(plyHeader("binary_little_endian", "0"), "no usable splats");
  fails(plyHeader("binary_little_endian", "1") + plyRow(nan), "no usable splats");
  fails("ply\nformat binary_little_endian 1.0\nelement vertex 1\nproperty float x\nend_header\n1234", "no Gaussian");
}

TEST_CASE("splats: truncated and oversized .spz files are refused") {
  for (const char *name : {"v3_degree3.spz", "v4_degree4.spz", "degree3.ply", "degree3.compressed.ply"}) {
    const Bytes whole = read(kDir / name);
    for (std::size_t size = 0; size < whole.size(); size += size < 64 ? 1 : 37) {
      CAPTURE(name);
      CAPTURE(size);
      CHECK_FALSE(errorOf({whole.begin(), whole.begin() + static_cast<std::ptrdiff_t>(size)}, name).empty());
    }
  }
  // A count the stream table backs with nothing but its own claim.
  Bytes huge = read(kDir / "v4_degree0.spz");
  std::fill_n(huge.begin() + 8, 4, std::uint8_t{0xFF});
  CHECK_THROWS_AS((void)imp::importSplats(huge, "huge.spz"), x3d::ParseResourceLimitError);
  Bytes later = read(kDir / "v4_degree0.spz");
  later[4] = 5;
  CHECK(errorOf(later, "later.spz").find("version 5") != std::string::npos);
}

TEST_CASE("splats: a file is a splat capture or a mesh by its content") {
  const auto registry = imp::builtinBackends();
  REQUIRE(registry.select((kDir / "degree3.ply").string()));
  CHECK(registry.select((kDir / "degree3.ply").string())->name == "splats");
  CHECK(registry.select((kDir / "degree3.compressed.ply").string())->name == "splats");
  CHECK(registry.select("missing.SPZ")->name == "splats");

  // The start of a long file is enough.
  CHECK(imp::isSplatBytes(rawBytes(plyHeader("binary_little_endian", "6000000"))));

  const fs::path mesh = fs::temp_directory_path() / "x3d_splat_source_test_mesh.ply";
  std::ofstream(mesh, std::ios::binary) << "ply\nformat ascii 1.0\nelement vertex 1\nproperty float x\n"
                                           "property float y\nproperty float z\nend_header\n0 0 0\n";
  CHECK(registry.select(mesh.string()) == nullptr);
  std::string why;
  try {
    (void)imp::importFile(mesh.string());
  } catch (const std::exception &e) {
    why = e.what();
  }
  fs::remove(mesh);
  CHECK(why.find("X3D_CPP_BUILD_ASSIMP") != std::string::npos);
}

namespace {
std::size_t splatCount(const x3d::runtime::Scene &scene) {
  std::size_t n = 0;
  const auto walk = [&](const auto &self, const x3d::core::X3DNode &node) -> void {
    if (const auto *g = dynamic_cast<const x3d::nodes::GaussianSplats *>(&node)) n += g->getPositions().size();
    for (const auto &field : node.fields()) {
      if (!field.get) continue;
      const std::any value = field.get(node);
      if (const auto *one = std::any_cast<x3d::core::SFNode>(&value)) {
        if (*one) self(self, **one);
      } else if (const auto *many = std::any_cast<x3d::core::MFNode>(&value)) {
        for (const auto &child : *many)
          if (child) self(self, *child);
      }
    }
  };
  for (const auto &root : scene.rootNodes) walk(walk, *root);
  return n;
}
} // namespace

TEST_CASE("splats: importFile, importSplats and Inline build GaussianSplats") {
  const std::string spz = (kDir / "v4_degree4.spz").string();
  imp::ImportResult r = imp::importFile(spz);
  CHECK(r.report.backend == "splats");
  CHECK(r.report.emit.splats == 1);
  CHECK(r.document.version == "4.1");
  CHECK(splatCount(r.document.scene) == 24);
  CHECK(splatCount(imp::importSplats(read(spz), "a.spz").document.scene) == 24);

  const auto local = imp::meshInlineResolver();
  for (const char *url : {"v4_degree4.spz", "degree3.ply", "degree3.compressed.ply"}) {
    CAPTURE(url);
    const auto scene = local({url}, kDir.string());
    REQUIRE(scene);
    CHECK(splatCount(*scene) == 24);
  }

  // Bytes a host fetched. One that is not a capture is parsed as X3D.
  const auto hosted = imp::assetResolversWithGltf([&](const std::string &url, ex::AssetKind) {
    if (url == "https://example.org/a.spz") return ex::AssetResult::makeReady(read(spz));
    if (url == "https://example.org/b.ply?v=2") return ex::AssetResult::makeReady(read(kDir / "degree3.ply"));
    if (url == "https://example.org/x3d.ply")
      return ex::AssetResult::makeReady(rawBytes("<X3D version='4.0' profile='Full'><Scene><Group/></Scene></X3D>"));
    if (url == "https://example.org/slow.spz") return ex::AssetResult::makePending();
    return ex::AssetResult::makeFailed();
  });
  for (const char *url : {"a.spz", "b.ply?v=2"}) {
    const auto scene = hosted.inlineScene({url}, "https://example.org/");
    REQUIRE(scene);
    CHECK(splatCount(*scene) == 24);
  }
  const auto parsed = hosted.inlineScene({"missing.spz", "x3d.ply"}, "https://example.org/");
  REQUIRE(parsed);
  CHECK(parsed->rootNodes.size() == 1);
  CHECK_THROWS_AS(hosted.inlineScene({"slow.spz"}, "https://example.org/"), x3d::runtime::InlinePendingError);
}

namespace {
/// A .gltf whose one primitive is `payload` as an SPZ buffer view.
std::string spzGltf(const Bytes &payload, const std::string &extension, const std::string &bounds,
                    const std::string &count = "24", const std::string &view = "0") {
  const std::string size = std::to_string(payload.size());
  std::string s = R"({"asset":{"version":"2.0"},"extensionsUsed":["KHR_gaussian_splatting",")" + extension +
                  R"("],"extensionsRequired":["KHR_gaussian_splatting",")" + extension +
                  R"("],"scenes":[{"nodes":[0]}],"nodes":[{"mesh":0}],"buffers":[{"byteLength":)" + size +
                  R"(,"uri":"p.spz"}],"bufferViews":[{"buffer":0,"byteLength":)" + size + "}],";
  s += R"("accessors":[{"componentType":5126,"type":"VEC3","count":)" + count + bounds + "},";
  s += R"({"componentType":5126,"type":"VEC4","count":)" + count + "}],";
  s += R"("meshes":[{"primitives":[{"mode":0,"attributes":{"POSITION":0,)"
       R"("KHR_gaussian_splatting:ROTATION":1},"extensions":{"KHR_gaussian_splatting":{"kernel":"ellipse",)"
       R"("colorSpace":"lin_rec709_display","extensions":{")" + extension + R"(":{"bufferView":)" + view + "}}}}}]}]}";
  return s;
}
imp::ImportResult importSpzGltf(const std::string &json, const Bytes &payload) {
  return imp::importGltf(rawBytes(json), "t.gltf", "https://example.org/", [&](const std::string &, ex::AssetKind) {
    return ex::AssetResult::makeReady(payload);
  });
}
} // namespace

TEST_CASE("splats: SPZ in glTF") {
  const Truth truth;
  SFVec3f lo = truth.centre(0), hi = lo;
  for (std::size_t i = 1; i < truth.n; ++i) {
    const SFVec3f p = truth.centre(i);
    lo = {std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = {std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
  const auto bounds = [](SFVec3f a, SFVec3f b) {
    const auto list = [](SFVec3f v) {
      return "[" + std::to_string(v.x) + "," + std::to_string(v.y) + "," + std::to_string(v.z) + "]";
    };
    return ",\"min\":" + list(a) + ",\"max\":" + list(b);
  };
  const std::string name = "KHR_gaussian_splatting_compression_spz_2";
  const Bytes v3 = read(kDir / "v3_degree3.spz"), v4 = read(kDir / "v4_degree4.spz");

  // The values as stored, which the bounds agree with.
  const auto direct = importSpzGltf(spzGltf(v3, name, bounds(lo, hi)), v3);
  compare(direct.scene, 3, kSpz);
  CHECK(direct.scene.meshes[0].splats->linearColor);
  CHECK(direct.report.emit.splats == 1);
  // The extension's earlier name, no bounds, SPZ version 4.
  compare(importSpzGltf(spzGltf(v4, "KHR_gaussian_splatting_compression_spz", ""), v4).scene, 3, kSpz);
  // Cesium ion's placeholder bounds say nothing about the axes.
  compare(importSpzGltf(spzGltf(v3, name, bounds({-1, -1, -1}, {1, 1, 1})), v3).scene, 3, kSpz);
  // A writer that kept .spz axes under glTF's left, up, front: a half turn about Y.
  compare(importSpzGltf(spzGltf(v3, name, bounds({-hi.x, lo.y, -hi.z}, {-lo.x, hi.y, -lo.z})), v3).scene, 3, kSpz,
          {-1, 1, -1});

  CHECK_THROWS_AS((void)importSpzGltf(spzGltf(v3, name, "", "23"), v3), std::runtime_error);
  CHECK_THROWS_AS((void)importSpzGltf(spzGltf(v3, name, "", "24", "7"), v3), std::runtime_error);
  CHECK_THROWS_AS((void)importSpzGltf(spzGltf(v3, name, "", "24", "-1"), v3), std::runtime_error);
  Bytes bad = v3;
  bad.resize(bad.size() / 2);
  CHECK_THROWS_AS((void)importSpzGltf(spzGltf(bad, name, ""), bad), std::runtime_error);
}
