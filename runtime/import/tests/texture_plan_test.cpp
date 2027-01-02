// texture_plan_test.cpp — planTextures(): one file per distinct image,
// pass-through of web formats, PNG encoding of raw texels, and reporting.
#include "TexturePlan.hpp"

#include "doctest/doctest.h"

#ifdef X3D_IMPORT_HAVE_STB
#include "StbTextureResolver.hpp"
#endif

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace imp = x3d::runtime::importer;
namespace fs = std::filesystem;

namespace {

// A valid 1x1 greyscale PNG.
std::vector<std::uint8_t> tinyPng() {
  return {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
          0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00, 0x00, 0x00, 0x3a, 0x7e, 0x9b,
          0x55, 0x00, 0x00, 0x00, 0x0a, 0x49, 0x44, 0x41, 0x54, 0x78, 0x5e, 0x63, 0xf8, 0x0f, 0x00, 0x01,
          0x01, 0x01, 0x00, 0x27, 0x09, 0xdd, 0xda, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae,
          0x42, 0x60, 0x82};
}

fs::path freshDir(const std::string &name) {
  const fs::path d = fs::temp_directory_path() / ("x3d_texture_plan_" + name);
  fs::remove_all(d);
  fs::create_directories(d);
  return d;
}

std::size_t fileCount(const fs::path &dir) {
  if (!fs::exists(dir)) return 0;
  return static_cast<std::size_t>(std::distance(fs::directory_iterator(dir), fs::directory_iterator()));
}

imp::TextureRef embedded(int i) {
  imp::TextureRef r;
  r.embeddedIndex = i;
  return r;
}

std::vector<std::uint8_t> readAll(const fs::path &p) {
  std::ifstream in(p, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

} // namespace

TEST_CASE("texture plan: identical images are written once") {
  imp::ImportScene s;
  imp::EmbeddedTexture t;
  t.key = "a";
  t.hintExt = "png";
  t.bytes = tinyPng();
  s.embedded = {t, t};
  imp::ImportMaterial m;
  m.textures.baseColor = embedded(0);
  m.textures.emissive = embedded(1);
  s.materials.push_back(m);
  const fs::path out = freshDir("dedup");
  imp::TexturePlanOptions o;
  o.assetsRoot = out.string();
  o.documentDir = out.string();
  imp::TexturePlanReport rep;
  const imp::TexturePlan plan = imp::planTextures(s, o, &rep);
  CHECK(fileCount(out / "assets") == 1);
  CHECK(rep.written == 1);
  CHECK(rep.deduplicated == 1);
  const std::string url = imp::urlForRef(plan, *m.textures.baseColor);
  CHECK(url.rfind("assets/", 0) == 0);
  CHECK(url.size() > 11);
  CHECK(url.substr(url.size() - 4) == ".png");
  CHECK(url == imp::urlForRef(plan, *m.textures.emissive));
}

TEST_CASE("texture plan: urls are relative to the document directory") {
  imp::ImportScene s;
  imp::EmbeddedTexture t;
  t.bytes = tinyPng();
  s.embedded = {t};
  imp::ImportMaterial m;
  m.textures.baseColor = embedded(0);
  s.materials.push_back(m);
  const fs::path out = freshDir("relative");
  imp::TexturePlanOptions o;
  o.assetsRoot = out.string();
  o.documentDir = (out / "scenes" / "deep").string();
  const imp::TexturePlan plan = imp::planTextures(s, o);
  CHECK(imp::urlForRef(plan, *m.textures.baseColor).rfind("../../assets/", 0) == 0);
}

TEST_CASE("texture plan: raw texels are encoded as PNG, external files are copied") {
  const fs::path out = freshDir("raw");
  const fs::path model = out / "model dir";
  fs::create_directories(model);
  {
    std::ofstream f(model / "my tex.png", std::ios::binary);
    const auto png = tinyPng();
    f.write(reinterpret_cast<const char *>(png.data()), static_cast<std::streamsize>(png.size()));
  }
  imp::ImportScene s;
  imp::EmbeddedTexture raw;
  raw.key = "raw";
  raw.width = 2;
  raw.height = 1;
  raw.bytes = {255, 0, 0, 255, 0, 255, 0, 128};
  s.embedded = {raw};
  imp::ImportMaterial m;
  m.textures.baseColor = embedded(0);
  m.textures.normal = imp::TextureRef{};
  m.textures.normal->externalPath = "my%20tex.png"; // URI-encoded, as glTF writes it
  m.textures.occlusion = imp::TextureRef{};
  m.textures.occlusion->externalPath = "missing.png";
  s.materials.push_back(m);
  imp::TexturePlanOptions o;
  o.assetsRoot = out.string();
  o.documentDir = out.string();
  o.modelDir = model.string();
  imp::TexturePlanReport rep;
  const imp::TexturePlan plan = imp::planTextures(s, o, &rep);
  const std::string rawUrl = imp::urlForRef(plan, *m.textures.baseColor);
  REQUIRE_FALSE(rawUrl.empty());
  const auto bytes = readAll(out / rawUrl);
  REQUIRE(bytes.size() > 8);
  CHECK(bytes[1] == 'P');
  CHECK(bytes[2] == 'N');
  CHECK(bytes[3] == 'G');
  const std::string extUrl = imp::urlForRef(plan, *m.textures.normal);
  REQUIRE_FALSE(extUrl.empty());
  CHECK(readAll(out / extUrl) == tinyPng());
  CHECK(imp::urlForRef(plan, *m.textures.occlusion).empty());
  REQUIRE(rep.missing.size() == 1);
  CHECK(rep.missing[0] == "missing.png");
}

TEST_CASE("texture plan: a format browsers cannot show is reported without a decoder") {
  imp::ImportScene s;
  imp::EmbeddedTexture t;
  t.key = "img.tga";
  t.hintExt = "tga";
  t.bytes = {0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 1, 0, 32, 8, 1, 2, 3, 4};
  s.embedded = {t};
  imp::ImportMaterial m;
  m.textures.baseColor = embedded(0);
  s.materials.push_back(m);
  const fs::path out = freshDir("tga");
  imp::TexturePlanOptions o;
  o.assetsRoot = out.string();
  o.documentDir = out.string();
  imp::TexturePlanReport rep;
  const imp::TexturePlan plan = imp::planTextures(s, o, &rep);
  CHECK(rep.notWebSafe.size() == 1);
  CHECK(imp::urlForRef(plan, *m.textures.baseColor).find(".tga") != std::string::npos);
}

TEST_CASE("texture plan: WebP is kept, also beside a decoder that cannot read it") {
  imp::ImportScene s;
  imp::EmbeddedTexture t;
  t.key = "mislabelled";
  t.hintExt = "png";
  t.bytes = {'R', 'I', 'F', 'F', 4, 0, 0, 0, 'W', 'E', 'B', 'P', 'V', 'P', '8', ' '};
  s.embedded = {t};
  imp::ImportMaterial m;
  m.textures.baseColor = embedded(0);
  s.materials.push_back(m);
  const fs::path out = freshDir("webp");
  imp::TexturePlanOptions o;
  o.assetsRoot = out.string();
  o.documentDir = out.string();
  o.decoder = [](const std::string &) { return x3d::runtime::extract::TexturePixelResult::makeFailed(); };
  imp::TexturePlanReport rep;
  const imp::TexturePlan plan = imp::planTextures(s, o, &rep);
  CHECK(rep.failed.empty());
  CHECK(rep.notWebSafe.size() == 1);
  const auto url = imp::urlForRef(plan, *m.textures.baseColor);
  CHECK(url.ends_with(".webp"));
  CHECK(readAll(out / url) == t.bytes);
}

TEST_CASE("texture plan: external paths outside the texture root are not read") {
  const fs::path out = freshDir("confine");
  const fs::path model = out / "model";
  fs::create_directories(model / "textures");
  for (const fs::path &p : {out / "secret.png", model / "textures" / "ok.png"}) {
    std::ofstream f(p, std::ios::binary);
    const auto png = tinyPng();
    f.write(reinterpret_cast<const char *>(png.data()), static_cast<std::streamsize>(png.size()));
  }
  imp::ImportScene s;
  imp::ImportMaterial m;
  m.textures.baseColor = imp::TextureRef{};
  m.textures.baseColor->externalPath = "textures/../textures/ok.png";
  m.textures.normal = imp::TextureRef{};
  m.textures.normal->externalPath = "../secret.png";
  m.textures.emissive = imp::TextureRef{};
  m.textures.emissive->externalPath = (out / "secret.png").string();
  s.materials.push_back(m);
  imp::TexturePlanOptions o;
  o.assetsRoot = (out / "site").string();
  o.documentDir = (out / "site").string();
  o.modelDir = model.string();
  imp::TexturePlanReport rep;
  imp::TexturePlan plan = imp::planTextures(s, o, &rep);
  CHECK_FALSE(imp::urlForRef(plan, *m.textures.baseColor).empty());
  CHECK(imp::urlForRef(plan, *m.textures.normal).empty());
  CHECK(imp::urlForRef(plan, *m.textures.emissive).empty());
  CHECK(rep.failed.size() == 2);

  // A wider root lets the relative escape through; an absolute path never is.
  o.textureRoot = out.string();
  rep = {};
  plan = imp::planTextures(s, o, &rep);
  CHECK_FALSE(imp::urlForRef(plan, *m.textures.normal).empty());
  CHECK(imp::urlForRef(plan, *m.textures.emissive).empty());
  CHECK(rep.failed.size() == 1);
}

TEST_CASE("texture plan: a packed texture takes each channel from its image") {
  const fs::path out = freshDir("packed");
  std::ofstream(out / "a.png") << "a";
  std::ofstream(out / "b.png") << "b";
  int decoded = 0;
  const auto decoder = [&](const std::string &path) {
    ++decoded;
    const bool a = fs::path(path).stem() == "a";
    x3d::runtime::extract::TexturePixels pixels;
    pixels.width = a ? 1 : 2;
    pixels.height = 1;
    if (a) pixels.rgba = {10, 20, 30, 255};
    else pixels.rgba = {100, 0, 0, 255, 200, 0, 0, 255};
    return x3d::runtime::extract::TexturePixelResult::makeReady(std::move(pixels));
  };
  imp::TextureRef a, b;
  a.externalPath = "a.png";
  b.externalPath = "b.png";
  imp::ImportScene s;
  imp::PackedTexture pack;
  pack.channels = {imp::PackedChannel{a, 0}, imp::PackedChannel{a, 1}, imp::PackedChannel::constant(1),
                   imp::PackedChannel{b, imp::PackedChannel::kCoverage, -1.0f, 1.0f}};
  pack.fallback = a;
  imp::ImportMaterial m;
  m.textures.baseColor = imp::addPacked(s, pack, a);
  m.textures.emissive = imp::addPacked(s, pack, b);
  CHECK(s.packed.size() == 1);
  s.materials.push_back(m);

  imp::TexturePlanOptions o;
  o.assetsRoot = out.string();
  o.documentDir = out.string();
  o.modelDir = out.string();
  o.decoder = decoder;
  imp::TexturePlanReport rep;
  imp::TexturePlan plan = imp::planTextures(s, o, &rep);
  CHECK(rep.packed == 1);
  CHECK(rep.written == 1);
  CHECK(decoded == 2);
  const std::string url = imp::urlForRef(plan, *m.textures.baseColor);
  REQUIRE(url.size() > 4);
#ifdef X3D_IMPORT_HAVE_STB
  const auto read = x3d::runtime::io::stb::makeStbTextureResolver()((out / url).string());
  REQUIRE(read.ready());
  CHECK(read.pixels->width == 2);
  CHECK(read.pixels->rgba == std::vector<std::uint8_t>{10, 20, 255, 155, 10, 20, 255, 55});
#endif

  // Without a decoder the fallback image stands in.
  o.decoder = nullptr;
  rep = {};
  plan = imp::planTextures(s, o, &rep);
  CHECK(rep.unpacked.size() == 1);
  CHECK(readAll(out / imp::urlForRef(plan, *m.textures.baseColor)) == std::vector<std::uint8_t>{'a'});
  CHECK(imp::urlForRef(imp::planTextureUrls(s, "http://h/"), *m.textures.baseColor).find("a.png") != std::string::npos);
}

TEST_CASE("texture plan: every missing image of a packed texture is named once") {
  const fs::path out = freshDir("packed_missing");
  std::ofstream(out / "a.png") << "a";
  imp::TextureRef a, b, c;
  a.externalPath = "a.png";
  b.externalPath = "b.png";
  c.externalPath = "c.png";
  imp::ImportScene s;
  imp::PackedTexture pack;
  pack.channels = {imp::PackedChannel::constant(1), imp::PackedChannel{b, 0}, imp::PackedChannel{c, 0},
                   imp::PackedChannel{b, 0}};
  imp::ImportMaterial m;
  m.textures.metallicRoughness = imp::addPacked(s, pack, b);
  s.materials.push_back(m);
  imp::TexturePlanOptions o;
  o.assetsRoot = o.documentDir = o.modelDir = out.string();
  o.decoder = [](const std::string &) {
    x3d::runtime::extract::TexturePixels pixels;
    pixels.width = pixels.height = 1;
    pixels.rgba = {1, 2, 3, 255};
    return x3d::runtime::extract::TexturePixelResult::makeReady(std::move(pixels));
  };
  imp::TexturePlanReport rep;
  imp::planTextures(s, o, &rep);
  CHECK(rep.missing == std::vector<std::string>{"b.png", "c.png"});
  CHECK(rep.unpacked.size() == 1);
}
