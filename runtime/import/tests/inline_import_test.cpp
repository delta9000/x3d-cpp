// inline_import_test.cpp — meshInlineResolver: an X3D 4.1 InlineGeometry (or
// an Inline) names a mesh file the import library reads, also from a nested
// X3D document loaded through the same resolver.
#include "ImportInlineResolver.hpp"
#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include "FieldRead.hpp"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using namespace x3d::runtime;

namespace {

void write(const fs::path &path, const std::string &text) {
  std::ofstream(path, std::ios::binary) << text;
}

std::string document(const std::string &body) {
  return "<X3D profile='Full' version='4.1'><Scene>" + body + "</Scene></X3D>";
}

std::shared_ptr<x3d::nodes::X3DNode> geometryOf(Scene &scene, const char *shape) {
  auto node = scene.resolve(shape);
  REQUIRE(node);
  const x3d::core::FieldInfo *f = findField(*node, "geometry");
  return std::any_cast<std::shared_ptr<x3d::nodes::X3DNode>>(f->get(*node));
}

} // namespace

TEST_CASE("meshInlineResolver: InlineGeometry reads a glTF file") {
  const fs::path dir = fs::temp_directory_path() / "x3d_inline_import_test";
  fs::remove_all(dir);
  fs::create_directories(dir / "sub");
  fs::copy_file(fs::path(X3D_IMPORT_FIXTURES) / "twobox.glb", dir / "sub" / "twobox.glb");
  write(dir / "sub" / "part.x3d",
        document(R"(<Shape DEF='Inner'><InlineGeometry url='"twobox.glb"'/></Shape>)"));
  write(dir / "scene.x3d", document(R"(
<Shape DEF='Direct'><InlineGeometry DEF='IG' solid='true' url='"sub/twobox.glb"'/></Shape>
<Inline url='"sub/part.x3d"'/>)"));

  std::vector<std::pair<std::string, bool>> loaded; // file, whether it is a model
  auto doc = x3d::codec::parseFile((dir / "scene.x3d").string(), "", {},
                                   x3d::codec::localFileProtoResolver,
                                   importer::meshInlineResolver(importer::builtinBackends(), [&](const std::string &path, const X3DDocument &, const importer::ImportReport *import) {
                                     loaded.emplace_back(fs::path(path).filename().string(), import != nullptr);
                                   }));
  // The observer sees every file once loaded, nested ones first, and which
  // are models.
  CHECK(std::ranges::count(loaded, std::pair<std::string, bool>{"twobox.glb", true}) == 2);
  CHECK(std::ranges::count(loaded, std::pair<std::string, bool>{"part.x3d", false}) == 1);
  for (const auto &w : doc.inlineWarnings) MESSAGE(w.detail);
  CHECK(doc.inlineWarnings.empty());
  auto direct = geometryOf(doc.scene, "Direct");
  REQUIRE(direct);
  CHECK(direct->nodeTypeName() == "IndexedTriangleSet");
  const x3d::core::FieldInfo *solid = findField(*direct, "solid");
  CHECK(std::any_cast<bool>(solid->get(*direct)));

  // The nested document's InlineGeometry loaded through the same resolver.
  bool nested = false;
  for (const auto &[node, original] : doc.scene.expandedInlines)
    if (original && original->nodeTypeName() == "InlineGeometry" && original.get() !=
        doc.scene.resolve("IG").get())
      nested = node->nodeTypeName() == "IndexedTriangleSet";
  CHECK(nested);
  fs::remove_all(dir);
}

namespace {

std::vector<std::uint8_t> bytesOf(const std::string &s) { return {s.begin(), s.end()}; }

std::vector<std::uint8_t> readFile(const fs::path &path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}

// One textured triangle: POSITION and TEXCOORD_0 in tri.bin, base colour from
// an external image, emissive from an embedded one.
std::string triangleGltf() {
  return R"({"asset":{"version":"2.0"},"scene":0,"scenes":[{"nodes":[0]}],
"nodes":[{"mesh":0}],
"meshes":[{"primitives":[{"attributes":{"POSITION":0,"TEXCOORD_0":1},"material":0}]}],
"materials":[{"pbrMetallicRoughness":{"baseColorTexture":{"index":0}},"emissiveTexture":{"index":1},
  "emissiveFactor":[1,1,1]}],
"textures":[{"source":0},{"source":1}],
"images":[{"uri":"tex/base.png"},{"uri":"data:image/png;base64,iVBORw0KGgo="}],
"buffers":[{"uri":"tri.bin","byteLength":60}],
"bufferViews":[{"buffer":0,"byteOffset":0,"byteLength":36},{"buffer":0,"byteOffset":36,"byteLength":24}],
"accessors":[{"bufferView":0,"componentType":5126,"count":3,"type":"VEC3","min":[0,0,0],"max":[1,1,0]},
  {"bufferView":1,"componentType":5126,"count":3,"type":"VEC2"}]})";
}

std::vector<std::uint8_t> triangleBin() {
  const float values[15] = {0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 1};
  const auto *p = reinterpret_cast<const std::uint8_t *>(values);
  return {p, p + sizeof values};
}

std::vector<std::string> textureUrls(const Scene &scene) {
  std::vector<std::string> urls;
  std::vector<std::shared_ptr<x3d::nodes::X3DNode>> stack(scene.rootNodes.begin(), scene.rootNodes.end());
  while (!stack.empty()) {
    auto node = stack.back();
    stack.pop_back();
    if (!node) continue;
    if (node->nodeTypeName() == "ImageTexture") {
      const auto *f = findField(*node, "url");
      for (const auto &u : std::any_cast<x3d::core::MFString>(f->get(*node))) urls.push_back(u);
    }
    for (const auto &info : node->fields()) {
      if (!info.get) continue;
      const auto value = info.get(*node);
      if (const auto *one = std::any_cast<std::shared_ptr<x3d::nodes::X3DNode>>(&value))
        stack.push_back(*one);
      else if (const auto *many = std::any_cast<x3d::core::MFNode>(&value))
        stack.insert(stack.end(), many->begin(), many->end());
    }
  }
  std::sort(urls.begin(), urls.end());
  return urls;
}

} // namespace

TEST_CASE("assetResolversWithGltf: Inlines load glTF through the host's asset policy") {
  std::map<std::string, std::vector<std::uint8_t>> served{
      {"https://example.org/models/tri.gltf", bytesOf(triangleGltf())},
      {"https://example.org/models/twobox.glb", readFile(fs::path(X3D_IMPORT_FIXTURES) / "twobox.glb")},
      {"https://example.org/part.x3d", bytesOf(document(R"(<Inline url='"models/twobox.glb"'/>)"))}};
  bool binReady = false;
  std::vector<std::string> asked;
  extract::AssetResolver assets = [&](const std::string &url, extract::AssetKind kind) {
    CHECK(kind == extract::AssetKind::Inline);
    asked.push_back(url);
    if (url == "https://example.org/models/tri.bin")
      return binReady ? extract::AssetResult::makeReady(triangleBin()) : extract::AssetResult::makePending();
    const auto it = served.find(url);
    return it == served.end() ? extract::AssetResult::makeFailed() : extract::AssetResult::makeReady(it->second);
  };
  const auto loaders = importer::assetResolversWithGltf(assets);

  // A buffer still on its way makes the Inline pending, not failed.
  CHECK_THROWS_AS(loaders.inlineScene({"models/tri.gltf"}, "https://example.org/"), InlinePendingError);
  binReady = true;
  auto tri = loaders.inlineScene({"models/tri.gltf"}, "https://example.org/");
  REQUIRE(tri);
  // Images are used in place: the external one by its resolved url, the
  // embedded one as a data: url. Nothing else was fetched for them.
  CHECK(textureUrls(*tri) == std::vector<std::string>{"data:image/png;base64,iVBORw0KGgo=",
                                                      "https://example.org/models/tex/base.png"});
  CHECK(std::find(asked.begin(), asked.end(), "https://example.org/models/tex/base.png") == asked.end());

  // A GLB nested in an X3D document loads through the same policy.
  auto part = loaders.inlineScene({"missing.glb", "part.x3d"}, "https://example.org/");
  REQUIRE(part);
  CHECK(std::find(asked.begin(), asked.end(), "https://example.org/missing.glb") != asked.end());
  CHECK(std::find(asked.begin(), asked.end(), "https://example.org/models/twobox.glb") != asked.end());

  // An X3D document served under a model name is parsed, not imported.
  served["https://example.org/x3d-named.glb"] = bytesOf(document("<Shape><Box/></Shape>"));
  auto named = loaders.inlineScene({"x3d-named.glb"}, "https://example.org/");
  REQUIRE(named);
  CHECK(named->rootNodes.size() == 1);

  // An embedded model (3D Tiles hands b3dm/i3dm GLBs over this way) needs no fetch.
  const auto glb = readFile(fs::path(X3D_IMPORT_FIXTURES) / "twobox.glb");
  std::string uri = "data:model/gltf-binary;base64,";
  static constexpr char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  for (std::size_t i = 0; i < glb.size(); i += 3) {
    const unsigned a = glb[i], b = i + 1 < glb.size() ? glb[i + 1] : 0, c = i + 2 < glb.size() ? glb[i + 2] : 0;
    uri += digits[a >> 2];
    uri += digits[((a & 3) << 4) | (b >> 4)];
    uri += i + 1 < glb.size() ? digits[((b & 15) << 2) | (c >> 6)] : '=';
    uri += i + 2 < glb.size() ? digits[c & 63] : '=';
  }
  asked.clear();
  auto embedded = loaders.inlineScene({uri}, "https://example.org/tiles/");
  REQUIRE(embedded);
  CHECK_FALSE(embedded->rootNodes.empty());
  CHECK(asked.empty());
}

TEST_CASE("assetResolversWithGltf: a model that names itself is a cycle, not a recursion") {
  const std::string self = document(R"(<Inline url='"self.x3d"'/>)");
  extract::AssetResolver assets = [&](const std::string &url, extract::AssetKind) {
    return url == "https://example.org/self.x3d" ? extract::AssetResult::makeReady(bytesOf(self))
                                                 : extract::AssetResult::makeFailed();
  };
  const auto loaders = importer::assetResolversWithGltf(assets);
  // The nested self-reference is rejected; the outer document still loads.
  auto scene = loaders.inlineScene({"self.x3d"}, "https://example.org/");
  CHECK(scene);
}

TEST_CASE("assetResolversWithGltf: a redirected model reads its buffer beside the final url") {
  std::vector<std::string> asked;
  const auto loaders = importer::assetResolversWithGltf([&](const std::string &url, extract::AssetKind) {
    asked.push_back(url);
    if (url == "https://example.org/latest.gltf")
      return extract::AssetResult::makeReady(bytesOf(triangleGltf()), "https://cdn.example.org/v2/tri.gltf");
    return url == "https://cdn.example.org/v2/tri.bin" ? extract::AssetResult::makeReady(triangleBin())
                                                       : extract::AssetResult::makeFailed();
  });
  const auto scene = loaders.inlineScene({"latest.gltf"}, "https://example.org/");
  REQUIRE(scene);
  CHECK(asked == std::vector<std::string>{"https://example.org/latest.gltf", "https://cdn.example.org/v2/tri.bin"});
  CHECK(textureUrls(*scene).back() == "https://cdn.example.org/v2/tex/base.png");
}

TEST_CASE("meshInlineResolver: a file that is not X3D is passed over") {
  const fs::path dir = fs::temp_directory_path() / "x3d_inline_import_not_x3d_test";
  fs::create_directories(dir);
  write(dir / "page.x3d", "<html><body>Not Found</body></html>");
  write(dir / "backup.x3d", document("<Transform DEF='Backup'/>"));
  const InlineResolver load = importer::meshInlineResolver();
  CHECK_FALSE(load({"page.x3d"}, dir.generic_string()));
  const auto scene = load({"page.x3d", "backup.x3d"}, dir.generic_string());
  REQUIRE(scene);
  CHECK(scene->resolve("Backup"));
  fs::remove_all(dir);
}

TEST_CASE("Inline loaders for models say why a file they got could not be used") {
  const std::string broken = "<X3D><Scene><Group></Scene></X3D>";
  const auto reason = [](const InlineResolver &load, const std::string &url, const std::string &base) {
    const LoadFailureScope failures;
    CHECK_FALSE(load({"missing.x3d", url}, base));
    REQUIRE_MESSAGE(failures.first().has_value(), url);
    CHECK(failures.first()->url == url);
    return failures.first()->reason;
  };
  const auto loaders = importer::assetResolversWithGltf([&](const std::string &url, extract::AssetKind) {
    if (url.ends_with("missing.x3d")) return extract::AssetResult::makeFailed();
    return extract::AssetResult::makeReady(bytesOf(url.ends_with(".gltf") ? "{\"asset\"" : broken));
  });
  CHECK(reason(loaders.inlineScene, "bad.x3d", "https://example.org").find("</Scene>") != std::string::npos);
  CHECK_FALSE(reason(loaders.inlineScene, "bad.gltf", "https://example.org").empty());

  const fs::path dir = fs::temp_directory_path() / "x3d_mesh_inline_malformed";
  fs::create_directories(dir);
  write(dir / "bad.x3d", broken);
  const InlineResolver load = importer::meshInlineResolver();
  CHECK(reason(load, "bad.x3d", dir.generic_string()).find("</Scene>") != std::string::npos);
  const LoadFailureScope failures;
  CHECK_FALSE(load({"missing.x3d"}, dir.generic_string()));
  CHECK_FALSE(failures.first());
  fs::remove_all(dir);
}

TEST_CASE("meshInlineResolver: what fails inside an Inlined file reaches the opened one") {
  const fs::path dir = fs::temp_directory_path() / "x3d_mesh_inline_nested";
  fs::create_directories(dir);
  write(dir / "bad.x3d", "<X3D><Scene><Group></Scene></X3D>");
  write(dir / "inner.x3d", document("<Inline DEF='Bad' url='\"bad.x3d\"'/><Inline DEF='Gone' url='\"gone.x3d\"'/>"));
  write(dir / "outer.x3d", document("<Inline url='\"inner.x3d\"'/>"));
  write(dir / "top.x3d", document("<Inline url='\"outer.x3d\"'/>"));
  const auto doc = x3d::codec::parseFile((dir / "top.x3d").string(), "", {},
                                         x3d::codec::localFileProtoResolver, importer::meshInlineResolver());
  write(dir / "full.x3d", "<X3D version='4.0' profile='Full'><Scene/></X3D>");
  write(dir / "inner.x3d", "<X3D version='4.0' profile='Interchange'><Scene><Group DEF='A'/>\n"
                           "<Inline url='\"full.x3d\"'/></Scene></X3D>");
  const auto beyond = x3d::codec::parseFile((dir / "top.x3d").string(), "", {},
                                            x3d::codec::localFileProtoResolver, importer::meshInlineResolver());
  fs::remove_all(dir);
  bool named = false;
  for (const auto &w : beyond.inlineWarnings)
    if (w.resource.reason == extract::ResourceDiagnostic::Reason::CapabilityMismatch) {
      named = true;
      const auto file = (dir / "inner.x3d").filename().string() + ": ";
      CHECK(w.detail.find(file) != std::string::npos);
      CHECK(w.detail.find(file) == w.detail.rfind(file));
      CHECK(w.detail.find("outer.x3d") == std::string::npos);
    }
  CHECK(named);
  REQUIRE(doc.inlineWarnings.size() == 2);
  CHECK(doc.inlineWarnings[0].detail.find("inner.x3d: Bad: ") != std::string::npos);
  CHECK(doc.inlineWarnings[0].detail.find("</Scene>") != std::string::npos);
  CHECK(doc.inlineWarnings[1].detail.find("inner.x3d: Gone: ") != std::string::npos);
}

TEST_CASE("meshInlineResolver: a document loaded after the parse keeps the limits in force") {
  const fs::path dir = fs::temp_directory_path() / "x3d_mesh_inline_limits";
  fs::create_directories(dir);
  write(dir / "child.x3d", document("<Group/><Group/><Group/>"));
  const InlineResolver load = importer::meshInlineResolver();
  CHECK(load({"child.x3d"}, dir.string()));
  x3d::codec::ParseLimits limits;
  limits.maxNodes = 2;
  const x3d::codec::LoadLimitsScope scope(limits);
  CHECK_THROWS_AS(load({"child.x3d"}, dir.string()), x3d::ParseResourceLimitError);
  fs::remove_all(dir);
}

TEST_CASE("meshInlineResolver: files that name each other are reported as a cycle") {
  const fs::path dir = fs::temp_directory_path() / "x3d_mesh_inline_cycle";
  fs::create_directories(dir);
  write(dir / "a.x3d", document(R"(<Inline url='"b.x3d"'/>)"));
  write(dir / "b.x3d", document(R"(<Inline DEF='Back' url='"a.x3d"'/>)"));
  const auto scene = importer::meshInlineResolver()({"a.x3d"}, dir.string());
  REQUIRE(scene);
  // The refused Inline is on record, so a running scene does not ask again.
  REQUIRE(scene->refusedInlines.size() == 1);
  CHECK(scene->refusedInlines.begin()->first.lock()->getDEF() == "Back");
  fs::remove_all(dir);
}
