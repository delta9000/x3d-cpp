#include "SceneExtractor.hpp"
#include "TextureExtract.hpp"

#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DRangeValidate.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "x3d/nodes/X3DBackgroundNode.hpp"

#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"

#include <any>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using x3d::test::setF;
using extract::TextureRef;

namespace {
std::shared_ptr<X3DNode> image(const std::string &url) {
  auto t = createX3DNode("ImageTexture");
  setF(t, "url", std::any(MFString{url}));
  return t;
}
extract::BackgroundDesc extractBound(const std::shared_ptr<X3DNode> &bg) {
  Scene scene;
  scene.addRootNode(bg);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0); // bind
  extract::SceneExtractor ex(ctx, scene);
  return ex.background();
}
} // namespace

TEST_CASE("BackgroundDesc: Background *Url faces and transparency reach the seam") {
  auto bg = createX3DNode("Background");
  setF(bg, "frontUrl", std::any(MFString{"missing.png", "front.png"}));
  setF(bg, "topUrl", std::any(MFString{"top.png"}));
  setF(bg, "transparency", std::any(0.25f));
  const extract::BackgroundDesc d = extractBound(bg);
  CHECK(d.front.source == TextureRef::Source::Url);
  CHECK(d.front.url == MFString{"missing.png", "front.png"}); // ordered fallback kept
  CHECK(d.top.url == MFString{"top.png"});
  CHECK(d.back.url.empty());
  CHECK(d.hasPanorama());
  CHECK(d.transparency == doctest::Approx(0.25f));
}

TEST_CASE("BackgroundDesc: a gradient-only Background has no panorama") {
  const extract::BackgroundDesc d = extractBound(createX3DNode("Background"));
  CHECK_FALSE(d.hasPanorama());
  CHECK(d.transparency == doctest::Approx(0.0f));
}

TEST_CASE("BackgroundDesc: TextureBackground face nodes reach the seam") {
  auto tb = createX3DNode("TextureBackground");
  setF(tb, "leftTexture", std::any(std::shared_ptr<X3DNode>(image("left.png"))));
  auto px = createX3DNode("PixelTexture");
  setF(px, "image", std::any(SFImage{1, 1, 3, {255, 0, 0}}));
  setF(tb, "bottomTexture", std::any(std::shared_ptr<X3DNode>(px)));
  const extract::BackgroundDesc d = extractBound(tb);
  CHECK(d.left.source == TextureRef::Source::Url);
  CHECK(d.left.url == MFString{"left.png"});
  CHECK(d.bottom.source == TextureRef::Source::Inline);
  CHECK(d.bottom.inlinePixels.width == 1);
  CHECK(d.front.url.empty());
  CHECK(d.hasPanorama());

  // Url faces resolve through the ordinary TextureResolver path.
  std::vector<TextureRef> faces{d.left};
  int calls = 0;
  extract::resolveTextureRefs(faces, [&](const std::string &u) {
    ++calls;
    CHECK(u == "left.png");
    return extract::TexturePixelResult::makeFailed();
  });
  CHECK(calls == 1);
}

TEST_CASE("refOf: ComposedCubeMapTexture surfaces six face refs (CMT-1)") {
  auto cube = createX3DNode("ComposedCubeMapTexture");
  setF(cube, "frontTexture", std::any(std::shared_ptr<X3DNode>(image("f.png"))));
  setF(cube, "topTexture", std::any(std::shared_ptr<X3DNode>(image("t.png"))));
  const TextureRef r = extract::matsys::refOf(cube, TextureRef::Slot::BaseColor);
  REQUIRE(r.source == TextureRef::Source::Cube);
  REQUIRE(r.cubeFaces.size() == 6);
  CHECK(r.cubeFaces[0].url == MFString{"f.png"}); // front
  CHECK(r.cubeFaces[4].url == MFString{"t.png"}); // top
  CHECK(r.cubeFaces[1].url.empty());               // back unauthored

  std::vector<TextureRef> refs{r};
  std::vector<std::string> asked;
  extract::resolveTextureRefs(refs, [&](const std::string &u) {
    asked.push_back(u);
    return extract::TexturePixelResult::makeFailed();
  });
  CHECK(asked == std::vector<std::string>{"f.png", "t.png"});
}

TEST_CASE("refOf: ImageCubeMapTexture is a url cube ref resolved as one image (REQ-CUBE)") {
  auto cube = createX3DNode("ImageCubeMapTexture");
  setF(cube, "url", std::any(MFString{"missing.dds", "sky.dds"}));
  const TextureRef r = extract::matsys::refOf(cube, TextureRef::Slot::BaseColor);
  REQUIRE(r.source == TextureRef::Source::Cube);
  CHECK(r.cubeFaces.empty());
  CHECK(r.url == MFString{"missing.dds", "sky.dds"});

  // The resolver decodes the single image (six layers); MFString fallback.
  std::vector<TextureRef> refs{r};
  std::vector<std::string> asked;
  extract::resolveTextureRefs(refs, [&](const std::string &u) {
    asked.push_back(u);
    if (u != "sky.dds") return extract::TexturePixelResult::makeFailed();
    extract::TexturePixels px;
    px.width = px.height = 1;
    px.layers = 6;
    px.rgba.assign(24, 255);
    return extract::TexturePixelResult::makeReady(std::move(px));
  });
  CHECK(asked == std::vector<std::string>{"missing.dds", "sky.dds"});
  REQUIRE(refs[0].resolvedPixels.ready());
  CHECK(refs[0].resolvedPixels.pixels->layers == 6);

  // §9.3.2 load FALSE: no url candidates.
  setF(cube, "load", std::any(false));
  CHECK(extract::matsys::refOf(cube, TextureRef::Slot::BaseColor).url.empty());
}

TEST_CASE("TextureBackground preserves MultiTexture panorama face") {
  auto tb = createX3DNode("TextureBackground");
  auto multi = createX3DNode("MultiTexture");
  setF(multi, "texture", std::any(std::vector<std::shared_ptr<X3DNode>>{
      image("first.png"), image("second.png")}));
  setF(tb, "frontTexture", std::any(std::shared_ptr<X3DNode>(multi)));
  const extract::BackgroundDesc d = extractBound(tb);
  CHECK(d.hasPanorama());
  CHECK(d.front.source == TextureRef::Source::Multi);
  REQUIRE(d.front.multiStages.size() == 2);
  CHECK(d.front.multiStages[0].url == MFString{"first.png"});
  CHECK(d.front.multiStages[1].url == MFString{"second.png"});
}

TEST_CASE("Background reports decreasing sky and ground angles") {
  auto bg = std::dynamic_pointer_cast<X3DBackgroundNode>(createX3DNode("Background"));
  REQUIRE(bg != nullptr);
  bg->setSkyAngle(MFFloat{2.0f, 1.0f});
  bg->setGroundAngle(MFFloat{1.0f, 0.5f});
  const auto warnings = collectRangeWarnings(*bg);
  CHECK(warnings.size() == 2);
  CHECK(warnings[0].fieldName == "skyAngle");
  CHECK(warnings[0].detail.find("BACKGROUND_ANGLE_ORDER") != std::string::npos);
  CHECK(warnings[1].fieldName == "groundAngle");
  CHECK(warnings[1].detail.find("BACKGROUND_ANGLE_ORDER") != std::string::npos);
}

TEST_CASE("BackgroundDesc: panorama faces resolve through the TextureResolver, memoized") {
  auto bg = createX3DNode("Background");
  setF(bg, "frontUrl", std::any(MFString{"missing.png", "sky.png"}));
  setF(bg, "backUrl", std::any(MFString{"sky.png"}));
  Scene scene;
  scene.addRootNode(bg);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0); // bind
  int calls = 0;
  extract::TextureResolver resolver = [&](const std::string &url) {
    ++calls;
    if (url != "sky.png") return extract::TexturePixelResult::makeFailed();
    return extract::TexturePixelResult::makeReady(extract::TexturePixels{1, 1, {9, 9, 9, 255}});
  };
  const extract::SceneExtractor ex(ctx, scene, {}, resolver); // const: background() stays const
  const extract::BackgroundDesc d = ex.background();
  REQUIRE(d.front.resolvedPixels.ready()); // fell back past missing.png
  REQUIRE(d.back.resolvedPixels.ready());
  CHECK(d.front.resolvedPixels.pixels == d.back.resolvedPixels.pixels); // one decode, shared
  CHECK_FALSE(d.top.resolvedPixels.ready());
  const int first = calls;
  CHECK(first == 2); // missing.png failed (not memoized), sky.png once
  (void)ex.background();
  CHECK(calls == first + 1); // Ready memoized; the failed candidate is re-offered
}

TEST_CASE("BackgroundDesc: identity, orientation and revision track the bound value") {
  auto bg = createX3DNode("Background");
  setF(bg, "skyColor", std::any(MFColor{{0, 0, 1}}));
  auto parent = createX3DNode("Transform");
  setF(parent, "translation", std::any(SFVec3f{5, 6, 7}));
  setF(parent, "scale", std::any(SFVec3f{3, 3, 3}));
  x3d::test::addChild(parent, bg);
  Scene scene;
  scene.addRootNode(parent);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0);
  extract::SceneExtractor ex(ctx, scene);
  (void)ex.fullSnapshot();

  auto d1 = ex.background();
  CHECK(d1.node == bg.get());
  CHECK(d1.backgroundChanged);
  const std::uint64_t r1 = d1.revision;
  CHECK(r1 >= 1);
  // Translation and scale do not reach the orientation.
  for (int i = 0; i < 16; ++i)
    CHECK(d1.orientation.m[i] == doctest::Approx(Mat4::identity().m[i]));

  // Nothing changed: same revision, not changed, and delta says so.
  ctx.tick(1.0);
  CHECK_FALSE(ex.delta().backgroundChanged);
  auto d2 = ex.background();
  CHECK(d2.revision == r1);
  CHECK_FALSE(d2.backgroundChanged);

  // An ancestor rotation alone advances the revision.
  ctx.postEvent(parent.get(), "rotation", SFRotation{0, 1, 0, 1.5707963f});
  ctx.tick(2.0);
  CHECK(ex.delta().backgroundChanged);
  auto d3 = ex.background();
  CHECK(d3.revision == r1 + 1);
  CHECK(d3.backgroundChanged);
  // +X maps to -Z under a quarter turn about +Y.
  const SFVec3f x = d3.orientation.transformDirection({1, 0, 0});
  CHECK(x.z == doctest::Approx(-1.0f));
  CHECK(d3.orientation.m[12] == 0.0f);

  // A translation alone does not.
  ctx.postEvent(parent.get(), "translation", SFVec3f{0, 0, 0});
  ctx.tick(3.0);
  CHECK_FALSE(ex.delta().backgroundChanged);
  CHECK(ex.background().revision == r1 + 1);

  // A colour edit does.
  ctx.postEvent(bg.get(), "skyColor", MFColor{{1, 0, 0}});
  ctx.tick(4.0);
  CHECK(ex.delta().backgroundChanged);
  CHECK(ex.background().revision == r1 + 2);

  // Unbinding: identity goes, revision advances.
  ctx.postEvent(bg.get(), "set_bind", SFBool{false});
  ctx.tick(5.0);
  CHECK(ex.delta().backgroundChanged);
  auto d4 = ex.background();
  CHECK(d4.node == nullptr);
  CHECK(d4.revision == r1 + 3);
}

TEST_CASE("BackgroundDesc: orientation is the ancestors' rotations, whatever their scales") {
  auto bg = createX3DNode("Background");
  auto inner = createX3DNode("Transform");
  setF(inner, "rotation", std::any(SFRotation{0, 0, 1, 0.7f}));
  x3d::test::addChild(inner, bg);
  auto outer = createX3DNode("Transform");
  setF(outer, "rotation", std::any(SFRotation{1, 0, 0, 0.4f}));
  setF(outer, "scale", std::any(SFVec3f{4, 1, 0.5f}));
  x3d::test::addChild(outer, inner);
  Scene scene;
  scene.addRootNode(outer);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0);
  extract::SceneExtractor ex(ctx, scene);
  const Mat4 want = Mat4::rotation({1, 0, 0, 0.4f}) * Mat4::rotation({0, 0, 1, 0.7f});
  const Mat4 got = ex.background().orientation;
  for (int i = 0; i < 16; ++i) CHECK(got.m[i] == doctest::Approx(want.m[i]));
}

TEST_CASE("BackgroundDesc: a geographic frame turns the background, its scale does not") {
  auto oriented = [](SFVec3f scale) {
    auto bg = createX3DNode("Background");
    auto place = createX3DNode("GeoTransform");
    setF(place, "geoCenter", std::any(SFVec3d{0, 90, 0}));
    setF(place, "rotation", std::any(SFRotation{0, 1, 0, 0.5f}));
    setF(place, "scale", std::any(scale));
    setF(place, "scaleOrientation", std::any(SFRotation{0, 0, 1, 0.3f}));
    x3d::test::addChild(place, bg);
    Scene scene;
    scene.addRootNode(place);
    X3DExecutionContext ctx;
    ctx.buildSceneGraph(scene);
    ctx.tick(0.0);
    extract::SceneExtractor ex(ctx, scene);
    return ex.background().orientation;
  };
  const Mat4 plain = oriented({1, 1, 1});
  // The turn is about up at longitude 90 on the equator, geocentric +Y.
  const SFVec3f up = plain.transformDirection({0, 1, 0});
  CHECK(up.y == doctest::Approx(1));
  CHECK(plain.transformDirection({1, 0, 0}).x == doctest::Approx(std::cos(0.5)));
  const Mat4 scaled = oriented({4, 1, 0.5f});
  for (int i = 0; i < 16; ++i) CHECK(scaled.m[i] == doctest::Approx(plain.m[i]).epsilon(1e-3));
}

TEST_CASE("BackgroundDesc: a face turning Ready advances the revision") {
  bool ready = false;
  auto bg = createX3DNode("Background");
  setF(bg, "frontUrl", std::any(MFString{"front.png"}));
  Scene scene;
  scene.addRootNode(bg);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  ctx.tick(0.0);
  extract::MeshBuildOptions options;
  extract::TextureResolver resolver = [&](const std::string &) {
    if (!ready) return extract::TexturePixelResult::makePending();
    extract::TexturePixels px;
    px.width = px.height = 1;
    px.rgba = {255, 255, 255, 255};
    return extract::TexturePixelResult::makeReady(std::move(px));
  };
  extract::SceneExtractor ex(ctx, scene, options, resolver);
  (void)ex.fullSnapshot();
  auto pending = ex.background();
  CHECK(pending.front.resolvedPixels.status == extract::TextureResolveStatus::Pending);
  ctx.tick(1.0);
  CHECK_FALSE(ex.delta().backgroundChanged);
  ready = true;
  ctx.tick(2.0);
  CHECK(ex.delta().backgroundChanged);
  auto done = ex.background();
  CHECK(done.front.resolvedPixels.status == extract::TextureResolveStatus::Ready);
  CHECK(done.revision == pending.revision + 1);
}
