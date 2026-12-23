#include "TextExtract.hpp"

#include "GeoFrame.hpp"
#include "SceneExtractor.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"

#include "x3d/session.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/FontStyle.hpp"

#include <algorithm>
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::feq;

// Build a Text node with the given strings and an optional FontStyle child.
static std::shared_ptr<X3DNode>
makeText(const std::vector<std::string> &strs,
         const std::shared_ptr<X3DNode> &fontStyle = nullptr) {
  auto text = createX3DNode("Text");
  setF(text, "string", std::any(std::vector<std::string>(strs)));
  if (fontStyle) setF(text, "fontStyle", std::any(std::shared_ptr<X3DNode>(fontStyle)));
  return text;
}

// Test 1: single line "abc", default FontStyle, monospace stub.
//   advanceEm = 0.6, size = 1 => per-glyph advance = 0.6; natural = 1.8.
//   3 glyphs => 3 quads => 12 positions, 18 indices.
//   Default major BEGIN/leftToRight => pen starts at X=0, advances +X.
//   glyph 0 spans X[0,0.6], glyph 1 X[0.6,1.2], glyph 2 X[1.2,1.8].
//   Minor `FIRST` => baseline Y=0; cell Y[-0.2, 0.8].
TEST_CASE("text extract: single line quads") {
  auto text = makeText({"abc"});
  TextLayoutResult layout;
  MeshData m = buildTextMesh(*text, makeMonospaceStub(), &layout);

  CHECK_MESSAGE((m.isGlyphMesh), "single: isGlyphMesh");
  CHECK_FALSE(m.atlas.has_value());
  CHECK_MESSAGE((!m.solid), "single: two-sided (solid=false)");
  CHECK_MESSAGE((m.topology == Topology::Triangles), "single: triangles");
  CHECK_MESSAGE((m.positions.size() == 12), "single: 12 positions (3 quads)");
  CHECK_MESSAGE((m.indices.size() == 18), "single: 18 indices (3 quads)");
  CHECK_MESSAGE((m.texcoords.size() == 12), "single: 12 texcoords");
  CHECK_MESSAGE((m.normals.size() == 12), "single: 12 normals");

  // glyph 0 bottom-left at (0, -0.2); top-right at (0.6, 0.8).
  CHECK_MESSAGE((feq(m.positions[0].x, 0.0f) && feq(m.positions[0].y, -0.2f)),
        "single: glyph0 bottom-left");
  CHECK_MESSAGE((feq(m.positions[2].x, 0.6f) && feq(m.positions[2].y, 0.8f)),
        "single: glyph0 top-right");
  // glyph 2 spans X[1.2, 1.8].
  CHECK_MESSAGE((feq(m.positions[8].x, 1.2f)), "single: glyph2 left X");
  CHECK_MESSAGE((feq(m.positions[10].x, 1.8f)), "single: glyph2 right X");
  // Z is always 0 (Text in the Z=0 plane).
  for (const auto &p : m.positions) CHECK_MESSAGE((feq(p.z, 0.0f)), "single: Z=0 plane");

  // Layout outputs: width = natural = 1.8, height = size = 1.
  CHECK_MESSAGE((feq(layout.textBoundsX, 1.8f)), "single: textBoundsX=1.8");
  CHECK_MESSAGE((feq(layout.textBoundsY, 1.0f)), "single: textBoundsY=1.0");
  CHECK_MESSAGE((layout.lineBounds.size() == 1), "single: 1 lineBound");
  CHECK_MESSAGE((feq(layout.lineBounds[0].width, 1.8f)), "single: lineBounds width");
}

TEST_CASE("Text appearance UVs use the first justified origin and font height") {
  auto style = createX3DNode("FontStyle");
  setF(style, "size", std::any(2.0f));
  setF(style, "justify", std::any(std::vector<JustifyChoices>{JustifyChoices::END, JustifyChoices::BEGIN}));
  const auto text = makeText({"AB", "C"}, style);
  const FontMetrics metrics = [](const FontKey &) {
    GlyphMetrics glyph;
    glyph.advanceEm = 0.5f;
    glyph.hasAtlasUv = true;
    glyph.u0 = 0.125f;
    glyph.v0 = 0.25f;
    glyph.u1 = 0.375f;
    glyph.v1 = 0.5f;
    return GlyphResult::makeReady(glyph);
  };

  TextLayoutResult layout;
  const auto mesh = buildTextMesh(*text, metrics, &layout);
  REQUIRE(mesh.positions.size() == 12);
  REQUIRE(mesh.texcoordSets.size() == 1);
  const auto &appearance = mesh.texcoordSets.front();
  REQUIRE(appearance.size() == mesh.positions.size());
  const auto [originX, originY] = layout.lineBaselineOrigins.front();
  CHECK(originX == doctest::Approx(-2.0f));
  CHECK(originY == doctest::Approx(-1.6f));
  for (std::size_t i = 0; i < mesh.positions.size(); ++i) {
    CHECK(appearance[i].x == doctest::Approx((mesh.positions[i].x - originX) / 2.0f));
    CHECK(appearance[i].y == doctest::Approx((mesh.positions[i].y - originY) / 2.0f));
  }
  CHECK(appearance[8].x == doctest::Approx(0.5f));
  CHECK(appearance[8].y == doctest::Approx(-1.2f));
  CHECK(mesh.texcoords[0].x == 0.125f);
  CHECK(mesh.texcoords[2].y == 0.5f);
}

// TextSystem sends the outputs of several Text nodes in the order of the nodes
// in the scene, wherever the nodes happen to be in memory.
TEST_CASE("Text decodes UTF-8 in order and preserves combining glyph metrics") {
  const auto text = makeText({"é中😀", "e\xCC\x81" "Z"});
  std::vector<std::uint32_t> requested;
  FontMetrics fm = [&](const FontKey &key) {
    if (key.codepoint != kFontFamilyProbe) requested.push_back(key.codepoint);
    GlyphMetrics glyph;
    glyph.advanceEm = 0.5f;
    if (key.codepoint == 0x0301) {
      glyph.advanceEm = 0;
      glyph.hasGlyphBox = true;
      glyph.bearingX = -0.4f;
      glyph.sizeX = 0.25f;
      glyph.sizeY = 0.25f;
      glyph.top = 1.0f;
    }
    return GlyphResult::makeReady(glyph);
  };
  TextLayoutResult layout;
  const auto mesh = buildTextMesh(*text, fm, &layout);
  const std::vector<std::uint32_t> expected{U'é', U'中', U'😀', U'e', 0x0301, U'Z'};
  CHECK(requested == expected);
  const auto preflight = x3d::sdk::textGlyphRequest(*text);
  REQUIRE(preflight);
  CHECK(preflight->codepoints == expected);
  REQUIRE(mesh.positions.size() == 24);
  REQUIRE(layout.lineBounds.size() == 2);
  CHECK(layout.lineBounds[0].width == doctest::Approx(1.5));
  CHECK(layout.lineBounds[1].width == doctest::Approx(1.0));
  CHECK(mesh.positions[16].x == doctest::Approx(0.1));
  CHECK(mesh.positions[20].x == doctest::Approx(0.5));

  // Without a font service, the conservative width has one cell per scalar
  // rather than one per UTF-8 byte.
  const auto ascii = makeText({"abc"});
  const auto multi = makeText({"é中😀"});
  const auto projection = x3d::runtime::geo::builtinProjectionOwner();
  CHECK(localGeometryBounds(ascii.get(), *projection).max.x ==
        localGeometryBounds(multi.get(), *projection).max.x);
}

TEST_CASE("Text replaces malformed UTF-8 without passing invalid scalars to glyph lookup") {
  const auto bytes = std::string("\xC0\xAF") + 'B' + "\xED\xA0\x80" + 'C' +
                     "\xF4\x90\x80\x80" + 'D' + "\xE2" + 'E';
  const auto text = makeText({bytes});
  std::vector<std::uint32_t> requested;
  FontMetrics fm = [&](const FontKey &key) {
    if (key.codepoint != kFontFamilyProbe) requested.push_back(key.codepoint);
    GlyphMetrics glyph;
    glyph.advanceEm = 1.0f;
    return GlyphResult::makeReady(glyph);
  };
  TextLayoutResult layout;
  const auto mesh = buildTextMesh(*text, fm, &layout);
  const std::vector<std::uint32_t> expected{0xFFFD, U'B', U'C', U'D', U'E'};
  CHECK(requested == expected);
  const auto preflight = x3d::sdk::textGlyphRequest(*text);
  REQUIRE(preflight);
  CHECK(preflight->codepoints == expected);
  REQUIRE(layout.lineBounds.size() == 1);
  CHECK(layout.lineBounds[0].width == doctest::Approx(14.0));
  CHECK(mesh.positions.size() == 56);
}

TEST_CASE("Positioned text runs drive mesh ink, bounds and Text outputs") {
  constexpr std::string_view cluster = "e\xCC\x81" "Z";
  auto doc = x3d::codec::parseDocument(
      R"(<X3D profile='Full' version='4.0'><Scene><Shape><Text DEF='Label'
        string='"éZ"' maxExtent='1'><FontStyle language='en-US'/></Text></Shape></Scene></X3D>)");
  x3d::sdk::SessionOptions options;
  options.meshOptions.fontShaper = [&](const TextShapingRequest &request) -> std::optional<ShapedTextLine> {
    if (request.text != cluster) return std::nullopt;
    CHECK(request.family == "SERIF");
    CHECK(request.style == "PLAIN");
    CHECK(request.language == "en-US");
    CHECK(request.horizontal);
    CHECK(request.leftToRight);
    CHECK(request.topToBottom);
    GlyphMetrics box;
    box.hasGlyphBox = true;
    box.sizeX = 0.5f;
    box.sizeY = 1.0f;
    box.top = 1.0f;
    box.hasAtlasUv = true;
    box.atlas = 42;
    box.u1 = box.v1 = 0.5f;

    ShapedTextLine line;
    line.advanceEm = 2;
    line.glyphs = {{-0.2f, 0.25f, GlyphResult::makeReady(box)},
                   {1.2f, 0, GlyphResult::makeReady(box)}};
    return line;
  };
  auto session = x3d::sdk::RuntimeSession::create(std::move(doc), std::move(options));
  const auto text = std::dynamic_pointer_cast<Text>(session->scene().resolve("Label"));
  REQUIRE(text);
  auto &extractor = session->extractor();
  session->tick(0);
  const auto delta = session->fullSnapshot();
  REQUIRE(delta.added.size() == 1);
  const auto &mesh = *extractor.item(delta.added.front()).mesh;
  REQUIRE(mesh.positions.size() == 8); // a cluster became one drawn glyph
  REQUIRE(mesh.atlas);
  CHECK(*mesh.atlas == 42);
  CHECK(mesh.positions[0].x == doctest::Approx(-0.1));
  CHECK(mesh.positions[2].y == doctest::Approx(1.25));
  CHECK(mesh.positions[4].x == doctest::Approx(0.6));
  CHECK(mesh.texcoords[2].y == doctest::Approx(0.5));
  CHECK(text->getOrigin().x == doctest::Approx(-0.1));
  CHECK(text->getOrigin().y == doctest::Approx(1.25));
  CHECK(text->getTextBounds().x == doctest::Approx(1.1));
  CHECK(text->getTextBounds().y == doctest::Approx(1.45));
  REQUIRE(text->getLineBounds().size() == 1);
  CHECK(text->getLineBounds().front() == text->getTextBounds());
  const auto bounds = session->context().localBounds(text.get());
  CHECK(bounds.min.x == doctest::Approx(text->getOrigin().x));
  CHECK(bounds.max.y == doctest::Approx(text->getOrigin().y));

  REQUIRE(session->context().writeField(text.get(), "string", MFString{"a", "b"}) == FieldWriteResult::Ok);
  session->tick(1);
  const auto fallback = session->delta();
  REQUIRE(fallback.updatedGeometry.size() == 1);
  const auto &scalarMesh = *extractor.item(fallback.updatedGeometry.front()).mesh;
  CHECK(scalarMesh.positions.size() == 8);
  CHECK_FALSE(scalarMesh.atlas);
  REQUIRE(text->getLineBounds().size() == 2);
  CHECK(text->getTextBounds().x == doctest::Approx(0.6));
}

TEST_CASE("Positioned glyph bearings follow vertical coordinates and pending atlas state") {
  auto font = createX3DNode("FontStyle");
  setF(font, "horizontal", std::any(false));
  setF(font, "topToBottom", std::any(false));
  const auto text = makeText({"A"}, font);
  bool pending = true;
  const FontShaper shaper = [&](const TextShapingRequest &request) {
    CHECK_FALSE(request.horizontal);
    CHECK_FALSE(request.topToBottom);
    ShapedTextLine line;
    line.advanceEm = 2.0f;
    GlyphMetrics box;
    box.hasGlyphBox = true;
    box.bearingX = -0.15f;
    box.sizeX = 0.3f;
    box.sizeY = 0.25f;
    box.top = 0.5f;
    box.hasAtlasUv = true;
    box.atlas = 17;
    line.glyphs = {{0, 1.0f, pending ? GlyphResult::makePending() : GlyphResult::makeReady(box)}};
    return std::optional{line};
  };

  text_detail::GlyphDependencies deps;
  TextLayoutResult layout;
  CHECK(buildTextMesh(*text, {}, &layout, &deps, shaper).positions.empty());
  CHECK(deps.pending);
  REQUIRE(layout.lineBounds.size() == 1);
  CHECK(layout.lineBounds.front().height == doctest::Approx(2));
  pending = false;
  const auto mesh = buildTextMesh(*text, {}, &layout, &deps, shaper);
  REQUIRE(mesh.positions.size() == 4);
  CHECK_FALSE(deps.pending);
  CHECK(deps.atlases.contains(17));
  CHECK(mesh.positions[0].y == doctest::Approx(1.25));
  CHECK(mesh.positions[2].y == doctest::Approx(1.5));
}

TEST_CASE("text extract: TextSystem sends outputs in scene order") {
  Scene scene;
  std::vector<std::shared_ptr<X3DNode>> texts;
  for (int i = 0; i < 32; ++i) {
    texts.push_back(makeText({"abc"}, createX3DNode("FontStyle")));
    auto shape = createX3DNode("Shape");
    setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(texts.back())));
    scene.addRootNode(shape);
  }
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachText(scene, ctx);
  std::vector<const X3DNode *> order;
  for (const auto &text : texts)
    ctx.addFieldWriteListener(text.get(), [&order, node = text.get()](const FieldAddress &a) {
      if (a.node == node && a.field == "origin") order.push_back(node);
    });
  ctx.tick(0.0);
  REQUIRE(order.size() == texts.size());
  for (std::size_t i = 0; i < texts.size(); ++i) CHECK(order[i] == texts[i].get());
}

// Test 2: TextSystem sends origin, lineBounds and textBounds (§15.4.2) as
// events at the timestamp of each redraw, so a listener (a ROUTE) sees them in
// the same tick; a FontStyle edit is a redraw too.
TEST_CASE("text extract: TextSystem outputs") {
  auto fontStyle = createX3DNode("FontStyle");
  auto text = makeText({"abc"}, fontStyle);
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(text)));
  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachText(scene, ctx);
  std::vector<std::string> events;
  ctx.addFieldWriteListener(text.get(), [&](const FieldAddress &a) {
    if (a.node == text.get()) events.push_back(a.field);
  });

  ctx.tick(0.0);
  auto *tn = dynamic_cast<Text *>(text.get());
  REQUIRE(tn != nullptr);
  CHECK(std::count(events.begin(), events.end(), "textBounds") == 1);
  CHECK(std::count(events.begin(), events.end(), "lineBounds") == 1);
  CHECK(std::count(events.begin(), events.end(), "origin") == 1);
  CHECK(feq(tn->getTextBounds().x, 1.8f));
  CHECK(feq(tn->getTextBounds().y, 1.0f));
  REQUIRE(tn->getLineBounds().size() == 1);
  CHECK(feq(tn->getLineBounds()[0].x, 1.8f));
  // origin = upper-left of textBounds: X=0 (BEGIN/ltr), Y=ascender=0.8.
  CHECK(feq(tn->getOrigin().x, 0.0f));
  CHECK(feq(tn->getOrigin().y, 0.8f));
  CHECK(feq(tn->getOrigin().z, 0.0f));

  // Nothing changed: no events.
  events.clear();
  ctx.tick(0.1);
  CHECK(events.empty());

  // A string input redraws in the same tick.
  events.clear();
  ctx.postEvent(text.get(), "string", std::any(MFString{"abcdef", "x"}));
  ctx.tick(0.2);
  CHECK(std::count(events.begin(), events.end(), "textBounds") == 1);
  CHECK(feq(tn->getTextBounds().x, 3.6f));
  CHECK(tn->getLineBounds().size() == 2);

  // A FontStyle edit redraws even when the bounds come out the same.
  events.clear();
  ctx.postEvent(fontStyle.get(), "justify", std::vector<JustifyChoices>{JustifyChoices::BEGIN});
  ctx.tick(0.3);
  CHECK(std::count(events.begin(), events.end(), "origin") == 1);
  CHECK(std::count(events.begin(), events.end(), "textBounds") == 1);
}

// Test 3: two lines, FontStyle spacing=2 => line1 baseline at Y=-2.
//   "ab" (2 glyphs) + "cd" (2 glyphs) => 4 quads => 16 positions.
//   line0 baseline Y=0, line1 baseline Y=-2 (topToBottom default, `FIRST` minor).
TEST_CASE("text extract: two lines spacing") {
  auto fontStyle = createX3DNode("FontStyle");
  setF(fontStyle, "spacing", std::any(2.0f));
  auto text = makeText({"ab", "cd"}, fontStyle);

  TextLayoutResult layout;
  MeshData m = buildTextMesh(*text, makeMonospaceStub(), &layout);

  CHECK_MESSAGE((m.positions.size() == 16), "two: 16 positions (4 quads)");
  // line0 glyph0 cell Y around baseline 0: bottom-left Y=-0.2.
  CHECK_MESSAGE((feq(m.positions[0].y, -0.2f)), "two: line0 cell Y at baseline 0");
  // line1 is the 3rd quad (index 8): baseline Y=-2 => cell Y bottom -2.2.
  CHECK_MESSAGE((feq(m.positions[8].y, -2.2f)), "two: line1 cell Y at baseline -2");
  // textBoundsY = (N-1)*spacing*size + size = 1*2 + 1 = 3.
  CHECK_MESSAGE((feq(layout.textBoundsY, 3.0f)), "two: textBoundsY=3");
}

// Test 4: SceneExtractor full walk over Shape>Text emits a glyph mesh and sets
// the Text node outputs (the wired dispatch hook).
TEST_CASE("text extract: scene extractor text") {
  auto text = makeText({"hi"}); // 2 glyphs
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(text)));

  Scene scene;
  scene.addRootNode(shape);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene); // default MeshBuildOptions => monospace stub.
  auto snap = ex.fullSnapshot();

  CHECK_MESSAGE((snap.added.size() == 1), "scene: one render item emitted");
  const auto &item = ex.item(snap.added[0]);
  CHECK_MESSAGE((item.mesh->isGlyphMesh), "scene: glyph mesh flagged");
  CHECK_MESSAGE((item.mesh->positions.size() == 8), "scene: 2 glyphs => 8 positions");
  CHECK_MESSAGE((item.mesh->indices.size() == 12), "scene: 2 glyphs => 12 indices");

}

// Test 5: atlas-UV FontMetrics seam threads u0,v0,u1,v1 onto the glyph quads.
TEST_CASE("text extract: atlas uv seam") {
  // A seam that returns a fixed atlas rect for every glyph.
  FontMetrics atlas = [](const FontKey &) -> GlyphResult {
    GlyphMetrics gm;
    gm.advanceEm = 0.5f;
    gm.bearingX = 0.1f;
    gm.sizeX = 0.25f;
    gm.sizeY = 0.4f;
    gm.top = 0.6f;
    gm.hasGlyphBox = true;
    gm.hasAtlasUv = true;
    gm.u0 = 0.1f; gm.v0 = 0.2f; gm.u1 = 0.3f; gm.v1 = 0.4f;
    return GlyphResult::makeReady(gm);
  };
  auto text = makeText({"a"}); // 1 glyph
  MeshData m = buildTextMesh(*text, atlas);

  CHECK(m.atlas == GlyphAtlasId{0});
  CHECK_MESSAGE((m.positions.size() == 4), "atlas: 1 quad");
  // texcoords: bottom-left (u0,v0), bottom-right (u1,v0), top-right (u1,v1),
  //            top-left (u0,v1).
  CHECK_MESSAGE((feq(m.texcoords[0].x, 0.1f) && feq(m.texcoords[0].y, 0.2f)),
        "atlas: BL uv");
  CHECK_MESSAGE((feq(m.texcoords[2].x, 0.3f) && feq(m.texcoords[2].y, 0.4f)),
        "atlas: TR uv");
  // True box is offset inside the advance cell and shorter than its width.
  CHECK_MESSAGE((feq(m.positions[0].x, 0.1f) && feq(m.positions[0].y, 0.2f)),
        "atlas: glyph box bottom-left");
  CHECK_MESSAGE((feq(m.positions[2].x, 0.35f) && feq(m.positions[2].y, 0.6f)),
        "atlas: glyph box top-right");
}

static std::shared_ptr<X3DNode> makeVerticalText(
    const std::vector<std::string>& strings, bool setLength = false,
    float length = 0.0f) {
  auto style = createX3DNode("FontStyle");
  setF(style, "horizontal", std::any(false));
  auto text = makeText(strings, style);
  if (setLength) setF(text, "length", std::any(std::vector<float>{length}));
  return text;
}

TEST_CASE("text extract: vertical stub legacy cells") {
  auto text = makeVerticalText({"ab"});
  TextLayoutResult layout;
  const MeshData m = buildTextMesh(*text, makeMonospaceStub(), &layout);
  CHECK((m.positions.size() == 8));
  const float x = layout.lineBaselineOrigins[0][0];
  const float y = layout.lineBaselineOrigins[0][1];
  // Original vertical formulas: X=baselineX-0.2..baselineX+0.8,
  // Y=pen..pen-0.6 per glyph (topToBottom=true).
  CHECK((feq(m.positions[0].x, x - 0.2f) && feq(m.positions[0].y, y - 0.6f)));
  CHECK((feq(m.positions[2].x, x + 0.8f) && feq(m.positions[2].y, y)));
  CHECK((feq(m.positions[4].x, x - 0.2f) && feq(m.positions[4].y, y - 1.2f)));
  CHECK((feq(m.positions[6].x, x + 0.8f) && feq(m.positions[6].y, y - 0.6f)));
}

TEST_CASE("text extract: vertical length compresses y") {
  auto text = makeVerticalText({"ab"}, true, 0.6f);
  TextLayoutResult layout;
  const MeshData m = buildTextMesh(*text, makeMonospaceStub(), &layout);
  CHECK((m.positions.size() == 8));
  CHECK((feq(layout.lineBounds[0].height, 0.6f)));
  CHECK((feq(m.positions[0].y, -0.3f) && feq(m.positions[2].y, 0.0f)));
  CHECK((feq(m.positions[4].y, -0.6f) && feq(m.positions[6].y, -0.3f)));
}

TEST_CASE("text extract: vertical real glyph box") {
  auto text = makeVerticalText({"a"});
  FontMetrics fm = [](const FontKey&) {
    GlyphMetrics gm;
    gm.advanceEm = 0.5f;
    gm.bearingX = 0.1f;
    gm.sizeX = 0.4f;
    gm.sizeY = 0.3f;
    gm.top = 0.6f;
    gm.hasGlyphBox = true;
    return GlyphResult::makeReady(gm);
  };
  TextLayoutResult layout;
  const MeshData m = buildTextMesh(*text, fm, &layout);
  const float x = layout.lineBaselineOrigins[0][0];
  const float y = layout.lineBaselineOrigins[0][1];
  CHECK((feq(m.positions[0].x, x + 0.1f) && feq(m.positions[0].y, y - 0.6f)));
  CHECK((feq(m.positions[2].x, x + 0.5f) && feq(m.positions[2].y, y - 0.3f)));
}

// Test 6: a Failed glyph is skipped (no quad, no advance).
TEST_CASE("text extract: failed glyph skipped") {
  FontMetrics failing = [](const FontKey &) -> GlyphResult {
    return GlyphResult::makeFailed();
  };
  auto text = makeText({"xyz"});
  MeshData m = buildTextMesh(*text, failing);
  CHECK_MESSAGE((m.positions.empty()), "failed: no quads emitted");
  CHECK_MESSAGE((m.indices.empty()), "failed: no indices");
}

// a Text whose fontStyle is a ScreenFontStyle must honour pointSize.
// ScreenFontStyle has no 'size' field (only 'pointSize'), so the generic
// getField<float>("size") read silently defaulted to 1.0.
TEST_CASE("text extract: screenfontstyle pointsize") {
  auto text = createX3DNode("Text");
  auto sfs = createX3DNode("ScreenFontStyle");
  setF(sfs, "pointSize", std::any(12.0f));
  setF(text, "fontStyle", std::any(std::shared_ptr<X3DNode>(sfs)));
  std::string fam, sty;
  FontStyleParams fs = readFontStyleParams(*text, fam, sty);
  CHECK_MESSAGE((feq(fs.size, 12.0f)), "ScreenFontStyle.pointSize honoured as size");
}

// FontStyle.family is a fallback list (§15.4.1): the first family the
// backend supports wins, SERIF when none does; with no backend the first entry
// is kept. buildTextMesh asks the backend for the resolved family.
TEST_CASE("text extract: family fallback") {
  // A backend that only knows SANS and SERIF, recording the families asked for.
  std::vector<std::string> asked;
  FontMetrics fm = [&asked](const FontKey &k) {
    asked.push_back(k.family);
    GlyphResult g;
    if (k.family == "SANS" || k.family == "SERIF") {
      g.status = GlyphStatus::Ready;
      g.metrics.advanceEm = 0.5f;
    }
    return g;
  };
  CHECK_MESSAGE((resolveFontFamily({"Nonexistent", "SANS", "SERIF"}, "PLAIN", fm) == "SANS"),
        "family: skips an unsupported family for the next supported one");
  CHECK_MESSAGE((resolveFontFamily({"Nonexistent", "AlsoMissing"}, "PLAIN", fm) == "SERIF"),
        "family: falls back to SERIF when no listed family is supported");
  CHECK_MESSAGE((resolveFontFamily({}, "PLAIN", fm) == "SERIF"), "family: empty list -> SERIF");
  CHECK_MESSAGE((resolveFontFamily({"Nonexistent", "SANS"}, "PLAIN", FontMetrics{}) == "Nonexistent"),
        "family: without a backend the first listed family is kept");

  auto style = createX3DNode("FontStyle");
  setF(style, "family", std::any(std::vector<std::string>{"Nonexistent", "SANS"}));
  auto text = makeText({"ab"}, style);
  asked.clear();
  MeshData m = buildTextMesh(*text, fm);
  CHECK_MESSAGE((!asked.empty() && asked.back() == "SANS"),
        "family: glyphs are requested in the resolved family");
  CHECK_MESSAGE((m.positions.size() == 8), "family: both glyphs render (2 quads)");
}


TEST_CASE("delta oracle: Text delta refreshes every layout output including emptiness") {
  auto font = createX3DNode("FontStyle");
  auto text = makeText({"a"}, font), shape = createX3DNode("Shape");
  setF(shape, "geometry", text);
  Scene scene; scene.rootNodes = {shape};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  SceneExtractor ex(ctx, scene); REQUIRE(ex.fullSnapshot().added.size() == 1);
  auto *typed = dynamic_cast<Text *>(text.get()); REQUIRE(typed);
  for (int edit = 0; edit != 4; ++edit) {
    if (edit == 0) ctx.postEvent(text.get(), "string", MFString{"abcd"});
    if (edit == 1) ctx.postEvent(font.get(), "justify",
        std::vector<JustifyChoices>{JustifyChoices::END, JustifyChoices::END});
    if (edit == 2) ctx.postEvent(text.get(), "string", MFString{});
    if (edit == 3) ctx.postEvent(text.get(), "string", MFString{"a"});
    ctx.tick(1);
    const auto d = ex.delta();
    CHECK_FALSE((d.updatedGeometry.empty() && d.added.empty() && d.removed.empty()));
    const auto bounds = typed->getTextBounds();
    const auto lines = typed->getLineBounds();
    const auto origin = typed->getOrigin();
    SceneExtractor oracle(ctx, scene);
    const auto full = oracle.fullSnapshot();
    CHECK(bounds == typed->getTextBounds());
    CHECK(lines == typed->getLineBounds());
    CHECK(origin == typed->getOrigin());
    if (!full.added.empty())
      CHECK(ex.item(0).mesh->positions == oracle.item(full.added[0]).mesh->positions);
  }
}

TEST_CASE("delta oracle: pending glyph completion activates or refreshes Text") {
  bool partial = false;
  SUBCASE("initially empty") {}
  SUBCASE("partially available") { partial = true; }
  auto text = makeText({"ab"}), shape = createX3DNode("Shape");
  setF(shape, "geometry", text);
  Scene scene; scene.rootNodes = {shape};
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  bool ready = false;
  int calls = 0;
  MeshBuildOptions options;
  options.fontMetrics = [&](const FontKey &key) {
    ++calls;
    return ready || (partial && key.codepoint == 'a')
        ? makeMonospaceStub()(key) : GlyphResult::makePending();
  };
  SceneExtractor ex(ctx, scene, options);
  const auto initial = ex.fullSnapshot();
  CHECK(initial.added.size() == (partial ? 1 : 0));
  ready = true; ctx.tick(1);
  const auto d = ex.delta();
  CHECK((d.added.size() == 1 || d.updatedGeometry.size() == 1));
  REQUIRE(ex.itemCount() == 1);
  const auto actual = ex.item(0).mesh;
  const int resolvedCalls = calls;
  ctx.tick(2);
  CHECK(ex.delta().updatedGeometry.empty());
  CHECK(calls == resolvedCalls);
  SceneExtractor oracle(ctx, scene, options);
  REQUIRE(oracle.fullSnapshot().added.size() == 1);
  CHECK(actual->positions == oracle.item(0).mesh->positions);
}

static GlyphResult atlasGlyph(GlyphAtlasId atlas, float u) {
  GlyphMetrics glyph;
  glyph.advanceEm = 0.5f;
  glyph.hasAtlasUv = true;
  glyph.atlas = atlas;
  glyph.u0 = u;
  glyph.u1 = u + 0.1f;
  glyph.v1 = 0.2f;
  return GlyphResult::makeReady(glyph);
}

TEST_CASE("text extract: mixed shaping reuses fallback glyphs within a build") {
  const auto text = makeText({"", "xβx", "shaped", "A"});
  std::vector<std::uint32_t> queried;
  bool ready = false;
  const FontMetrics metrics = [&](const FontKey &key) {
    queried.push_back(key.codepoint);
    if (key.codepoint == U'β') return GlyphResult::makeFailed();
    if (key.codepoint == U'x' && !ready) return GlyphResult::makePending();
    return atlasGlyph(17, 0.125f);
  };
  const FontShaper shaper = [](const TextShapingRequest &request) -> std::optional<ShapedTextLine> {
    if (request.text != "shaped") return std::nullopt;
    auto glyph = atlasGlyph(17, 0.5f);
    glyph.metrics.hasGlyphBox = true;
    ShapedTextLine line;
    line.advanceEm = 1.0f;
    line.glyphs.push_back({0, 0, glyph});
    return line;
  };

  TextLayoutResult layout;
  text_detail::GlyphDependencies dependencies;
  auto mesh = buildTextMesh(*text, metrics, &layout, &dependencies, shaper);
  const std::vector<std::uint32_t> expected{U'A', U'x', U'β'};
  CHECK(queried == expected);
  CHECK(dependencies.pending);
  CHECK(mesh.atlas == GlyphAtlasId{17});
  REQUIRE(mesh.positions.size() == 8);
  CHECK(mesh.texcoords[0].x == 0.5f);
  CHECK(mesh.texcoords[4].x == 0.125f);
  REQUIRE(layout.lineBounds.size() == 4);
  CHECK(layout.lineBounds[1].width == 0.0f);

  ready = true;
  queried.clear();
  mesh = buildTextMesh(*text, metrics, &layout, &dependencies, shaper);
  CHECK(queried == expected);
  CHECK_FALSE(dependencies.pending);
  REQUIRE(mesh.positions.size() == 16);
  CHECK(mesh.texcoords[8].x == 0.5f);
  CHECK(layout.lineBounds[1].width == 1.0f);
}

static SFNode shapeWithGeometry(const SFNode &geometry) {
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", geometry);
  return shape;
}

TEST_CASE("text atlas: invalidation refreshes only placements using that atlas") {
  auto text = makeText({"aa", ""});
  Scene scene;
  scene.rootNodes = {shapeWithGeometry(text), shapeWithGeometry(text),
                     shapeWithGeometry(makeText({"b"})),
                     shapeWithGeometry(makeText({"c"})),
                     shapeWithGeometry(createX3DNode("Box"))};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  std::vector<std::uint32_t> queried;
  float u = 0.1f;
  bool probeReady = true;
  MeshBuildOptions options;
  options.fontMetrics = [&](const FontKey &key) {
    queried.push_back(key.codepoint);
    switch (key.codepoint) {
    case U'a': return atlasGlyph(42, u);
    case U'b': return atlasGlyph(77, 0.3f);
    case U'A': return probeReady ? atlasGlyph(99, 0.3f) : GlyphResult::makePending();
    default: return makeMonospaceStub()(key);
    }
  };
  SceneExtractor ex(ctx, scene, options);
  const auto initial = ex.fullSnapshot();
  REQUIRE(initial.added.size() == 5);
  const auto a = initial.added[0], instance = initial.added[1];
  const auto b = initial.added[2], stub = initial.added[3], box = initial.added[4];
  const auto aMesh = ex.item(a).mesh, bMesh = ex.item(b).mesh;
  const auto stubMesh = ex.item(stub).mesh, boxMesh = ex.item(box).mesh;
  const auto aGeometry = ex.item(a).geometry;
  CHECK(aMesh == ex.item(instance).mesh);
  CHECK(aMesh->atlas == GlyphAtlasId{42});
  CHECK(aMesh->atlasRevision == 0);
  CHECK(bMesh->atlas == GlyphAtlasId{77});
  CHECK_FALSE(stubMesh->atlas.has_value());
  CHECK_FALSE(boxMesh->atlas.has_value());
  CHECK(std::count(queried.begin(), queried.end(), U'a') == 1);

  queried.clear();
  ex.invalidateGlyphs(99); // A line-extents probe is never an atlas dependency.
  CHECK(ex.delta().updatedGeometry.empty());
  CHECK(queried.empty());

  u = 0.6f;
  probeReady = false;
  ex.invalidateGlyphs(42);
  ex.invalidateGlyphs(42);
  const auto changed = ex.delta(); // A scene tick is unnecessary.
  CHECK(changed.added.empty());
  CHECK(changed.removed.empty());
  const std::vector<RenderItemId> expected{a, instance};
  CHECK(std::is_permutation(changed.updatedGeometry.begin(), changed.updatedGeometry.end(),
                            expected.begin(), expected.end()));
  CHECK(ex.item(a).geometry != aGeometry);
  CHECK(ex.item(a).geometry == ex.item(instance).geometry);
  const auto updated = ex.item(a).mesh;
  REQUIRE(updated->texcoords.size() == 8);
  CHECK(updated == ex.item(instance).mesh);
  CHECK(updated->atlas == GlyphAtlasId{42});
  CHECK(updated->atlasRevision == 2);
  CHECK(updated->texcoords.front().x == doctest::Approx(0.6f));
  CHECK(aMesh->texcoords.front().x == doctest::Approx(0.1f));
  CHECK(ex.item(b).mesh == bMesh);
  CHECK(ex.item(stub).mesh == stubMesh);
  CHECK(ex.item(box).mesh == boxMesh);
  CHECK(std::count(queried.begin(), queried.end(), U'a') == 1);
  CHECK(std::count(queried.begin(), queried.end(), U'b') == 0);
  CHECK(std::count(queried.begin(), queried.end(), U'c') == 0);

  queried.clear();
  CHECK(ex.delta().updatedGeometry.empty());
  ctx.tick(1);
  CHECK(ex.delta().updatedGeometry.empty()); // A pending probe alone does not retry.
  CHECK(queried.empty());
}

TEST_CASE("text atlas: conflicting glyphs suppress a mesh until the host reconciles them") {
  auto text = makeText({"xy"});
  auto light = createX3DNode("PointLight");
  setF(light, "on", false);
  setF(light, "global", true);
  Scene scene;
  scene.rootNodes = {light, shapeWithGeometry(text)};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  GlyphAtlasId xAtlas = 42, yAtlas = 42;
  MeshBuildOptions options;
  options.fontMetrics = [&](const FontKey &key) {
    return atlasGlyph(key.codepoint == U'x' ? xAtlas : yAtlas, 0.1f);
  };
  SceneExtractor ex(ctx, scene, options);
  const auto initial = ex.fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  const auto id = initial.added.front();
  const auto initialLights = ex.lightFrame();
  REQUIRE(id < initialLights->setOf.size());
  CHECK(initialLights->setOf[id] != LightFrame::kNoSet);

  yAtlas = 77; // One glyph moves to another atlas.
  ex.invalidateGlyphs(42);
  const auto conflict = ex.delta();
  CHECK(conflict.removed == std::vector<RenderItemId>{id});
  CHECK(conflict.updatedGeometry.empty());
  CHECK(conflict.added.empty());
  CHECK(ex.item(id).mesh->indices.empty());
  CHECK_FALSE(ex.item(id).mesh->atlas.has_value());
  const auto suppressedLights = ex.lightFrame();
  REQUIRE(id < suppressedLights->setOf.size());
  CHECK(suppressedLights->setOf[id] == LightFrame::kNoSet);
  CHECK(suppressedLights->revision > initialLights->revision);

  ctx.postEvent(light.get(), "on", true);
  ctx.tick(2);
  CHECK(ex.delta().lightsChanged);

  SceneExtractor initiallyMixed(ctx, scene, options);
  CHECK(initiallyMixed.fullSnapshot().added.empty());
  xAtlas = 77;
  initiallyMixed.invalidateGlyphs(42);
  REQUIRE(initiallyMixed.delta().added.size() == 1);

  const auto beforeRecovery = ex.lightFrame();
  ex.invalidateGlyphs(77);
  const auto recovered = ex.delta();
  CHECK(recovered.added == std::vector<RenderItemId>{id});
  CHECK(recovered.removed.empty());
  CHECK(recovered.updatedGeometry.empty());
  CHECK(ex.item(id).mesh->atlas == GlyphAtlasId{77});
  CHECK(ex.item(id).mesh->atlasRevision == 1);
  CHECK(ex.item(id).lights == std::vector<std::size_t>{0});
  const auto restoredLights = ex.lightFrame();
  REQUIRE(id < restoredLights->setOf.size());
  CHECK(restoredLights->setOf[id] != LightFrame::kNoSet);
  CHECK(restoredLights->revision > beforeRecovery->revision);
}

TEST_CASE("text atlas: a deselected mesh picks up the new revision when selected again") {
  auto sw = createX3DNode("Switch");
  setF(sw, "children", MFNode{shapeWithGeometry(makeText({"a"}))});
  setF(sw, "whichChoice", SFInt32{0});
  Scene scene;
  scene.rootNodes = {sw};
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  float u = 0.1f;
  MeshBuildOptions options;
  options.fontMetrics = [&](const FontKey &) { return atlasGlyph(42, u); };
  SceneExtractor ex(ctx, scene, options);
  const auto initial = ex.fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  const auto id = initial.added.front();
  ctx.postEvent(sw.get(), "whichChoice", SFInt32{-1});
  ctx.tick(1);
  CHECK(ex.delta().removed == std::vector<RenderItemId>{id});

  u = 0.6f;
  ex.invalidateGlyphs(42);
  const auto hidden = ex.delta();
  CHECK(hidden.updatedGeometry.empty());
  CHECK(hidden.added.empty());
  CHECK(hidden.removed.empty());

  ctx.postEvent(sw.get(), "whichChoice", SFInt32{0});
  ctx.tick(2);
  const auto revived = ex.delta();
  CHECK(revived.added == std::vector<RenderItemId>{id});
  CHECK(ex.item(id).mesh->atlasRevision == 1);
  CHECK(ex.item(id).mesh->texcoords.front().x == doctest::Approx(0.6f));
}

// §15.4.1 FontStyle.language reaches the backend in every FontKey: the family
// probe, the line metrics, and the glyphs; ScreenFontStyle too.
TEST_CASE("text extract: FontStyle language reaches font metrics") {
  for (const char *styleType : {"FontStyle", "ScreenFontStyle"}) {
    std::vector<std::string> languages;
    FontMetrics fm = [&languages](const FontKey &k) {
      languages.push_back(k.language);
      GlyphMetrics glyph;
      glyph.advanceEm = k.language == "zh-Hant" ? 0.5f : 0.75f;
      return GlyphResult::makeReady(glyph);
    };
    auto style = createX3DNode(styleType);
    setF(style, "language", std::any(std::string("zh-Hant")));
    auto text = makeText({"ab"}, style);
    TextLayoutResult layout;
    MeshData m = buildTextMesh(*text, fm, &layout);
    CHECK(m.positions.size() == 8);
    REQUIRE_FALSE(languages.empty());
    CHECK(std::ranges::all_of(languages, [](const auto &l) { return l == "zh-Hant"; }));
    std::string family, fontStyle;
    CHECK(readFontStyleParams(*text, family, fontStyle).language == "zh-Hant");
    const float hanWidth = layout.textBoundsX;

    languages.clear();
    setF(style, "language", std::any(std::string("ja-JP")));
    m = buildTextMesh(*text, fm, &layout);
    REQUIRE(m.positions.size() == 8);
    REQUIRE_FALSE(languages.empty());
    CHECK(std::ranges::all_of(languages, [](const auto &l) { return l == "ja-JP"; }));
    CHECK(layout.textBoundsX == doctest::Approx(hanWidth * 1.5f));
    CHECK(m.positions[6].x == doctest::Approx(layout.textBoundsX));
  }
}

// §15.4.2: Text.solid (default FALSE) reaches the glyph mesh.
TEST_CASE("text extract: Text solid") {
  auto text = makeText({"ab"});
  CHECK_FALSE(buildTextMesh(*text, FontMetrics{}).solid);
  setF(text, "solid", std::any(SFBool{true}));
  CHECK(buildTextMesh(*text, FontMetrics{}).solid);
}

TEST_CASE("text extract: vertical two columns spacing") {
  // §15.2.2.3/prose/3: for vertical text (horizontal = FALSE) successive lines
  // (columns) are advanced by size × spacing along signed X: +X when
  // leftToRight is TRUE, −X when FALSE. size = 2, spacing = 1.5 => step 3.
  auto fontStyle = createX3DNode("FontStyle");
  setF(fontStyle, "horizontal", std::any(false));
  setF(fontStyle, "size", std::any(2.0f));
  setF(fontStyle, "spacing", std::any(1.5f));

  // leftToRight TRUE (default): column 1 baseline X = column 0 + 3.
  {
    auto text = makeText({"ab", "cd"}, fontStyle);
    TextLayoutResult layout;
    MeshData m = buildTextMesh(*text, makeMonospaceStub(), &layout);
    REQUIRE(m.positions.size() == 16); // 2 columns × 2 glyphs × 4 verts
    const float x0 = layout.lineBaselineOrigins[0][0];
    const float x1 = layout.lineBaselineOrigins[1][0];
    CHECK_MESSAGE(feq(x1 - x0, 3.0f), "vert: col1 baseline X = col0 + size*spacing");
    // glyph quad X offsets mirror the horizontal test: cell spans
    // [baseline - 0.4*size, baseline + 0.2*size] with the monospace stub.
    CHECK_MESSAGE(feq(m.positions[0].x, x0 - 0.4f), "vert: col0 cell X left");
    CHECK_MESSAGE(feq(m.positions[8].x, x1 - 0.4f), "vert: col1 cell X left");
  }

  // leftToRight FALSE: successive columns advance in negative X.
  {
    setF(fontStyle, "leftToRight", std::any(false));
    auto text = makeText({"ab", "cd"}, fontStyle);
    TextLayoutResult layout;
    MeshData m = buildTextMesh(*text, makeMonospaceStub(), &layout);
    REQUIRE(m.positions.size() == 16);
    const float x0 = layout.lineBaselineOrigins[0][0];
    const float x1 = layout.lineBaselineOrigins[1][0];
    CHECK_MESSAGE(feq(x1 - x0, -3.0f), "vert rtl: col1 baseline X = col0 - size*spacing");
    CHECK_MESSAGE(feq(m.positions[8].x, x1 - 0.4f), "vert rtl: col1 cell X left");
  }
}

TEST_CASE("FontStyle leftToRight and language reach the shaper") {
  // X3D FontStyle: language and leftToRight are passed to the shaper unchanged.
  auto style = createX3DNode("FontStyle");
  setF(style, "language", std::any(std::string("ar")));
  setF(style, "leftToRight", std::any(false));
  auto text = makeText({"ab"}, style);
  bool sawRequest = false;
  std::string seenLanguage;
  bool seenLeftToRight = true;
  x3d::runtime::extract::FontShaper shaper = [&](const TextShapingRequest &r) -> std::optional<ShapedTextLine> {
    sawRequest = true;
    seenLanguage = std::string(r.language);
    seenLeftToRight = r.leftToRight;
    return std::nullopt; // fall back to per-scalar metrics
  };
  TextLayoutResult layout;
  buildTextMesh(*text, {}, &layout, nullptr, shaper);
  CHECK(sawRequest);
  CHECK(seenLanguage == "ar");
  CHECK_FALSE(seenLeftToRight);
}

TEST_CASE("leftToRight FALSE places the second glyph at smaller X") {
  auto style = createX3DNode("FontStyle");
  setF(style, "leftToRight", std::any(false));
  auto text = makeText({"ab"}, style);
  TextLayoutResult layout;
  const MeshData m = buildTextMesh(*text, makeMonospaceStub(), &layout);
  REQUIRE(m.positions.size() == 8);
  CHECK(m.positions[4].x < m.positions[0].x);
}

TEST_CASE("origin is the upper-left corner of the emitted textBounds") {
  // textBounds is an axis-aligned box in local axes; origin is its upper-left corner.
  // Ink of the emitted quads must span exactly [origin.x, origin.x + textBoundsX] by
  // [origin.y - textBoundsY, origin.y].
  auto text = makeText({"abc"});
  TextLayoutResult layout;
  const MeshData m = buildTextMesh(*text, makeMonospaceStub(), &layout);
  REQUIRE(!m.positions.empty());
  float minX = m.positions[0].x, maxX = minX, minY = m.positions[0].y, maxY = minY;
  for (const auto &p : m.positions) {
    minX = std::min(minX, p.x);
    maxX = std::max(maxX, p.x);
    minY = std::min(minY, p.y);
    maxY = std::max(maxY, p.y);
  }
  CHECK(feq(layout.originX, minX));
  CHECK(feq(layout.originY, maxY));
  CHECK(feq(maxX - minX, layout.textBoundsX));
  CHECK(feq(maxY - minY, layout.textBoundsY));
}

TEST_CASE("vertical topToBottom=FALSE advances glyphs along +Y") {
  // horizontal FALSE, topToBottom FALSE: each glyph's pen moves by advanceEm * size
  // in the +Y direction, so the second glyph sits 0.5 above the first.
  auto style = createX3DNode("FontStyle");
  setF(style, "horizontal", std::any(false));
  setF(style, "topToBottom", std::any(false));
  auto text = makeText({"ab"}, style);
  FontMetrics fm = [](const FontKey&) {
    GlyphMetrics gm;
    gm.advanceEm = 0.5f;
    gm.bearingX = 0.1f;
    gm.sizeX = 0.4f;
    gm.sizeY = 0.3f;
    gm.top = 0.6f;
    gm.hasGlyphBox = true;
    return GlyphResult::makeReady(gm);
  };
  TextLayoutResult layout;
  const MeshData m = buildTextMesh(*text, fm, &layout);
  REQUIRE(m.positions.size() == 8);
  CHECK(feq(m.positions[4].x, m.positions[0].x));
  CHECK(feq(m.positions[4].y - m.positions[0].y, 0.5f));
  CHECK(m.positions[4].y > m.positions[0].y);
}

TEST_CASE("text extract: a FontStyle edit redraws exactly the Texts that use it") {
  auto shared = createX3DNode("FontStyle"), other = createX3DNode("FontStyle");
  std::vector<std::shared_ptr<X3DNode>> texts{makeText({"a"}, shared), makeText({"b"}, other),
                                              makeText({"c"}, shared), makeText({"d"})};
  Scene scene;
  for (const auto &text : texts) {
    auto shape = createX3DNode("Shape");
    setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(text)));
    scene.addRootNode(shape);
  }
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachText(scene, ctx);
  std::vector<const X3DNode *> redrawn;
  ctx.addFieldWriteListener([&](const FieldAddress &a) {
    if (a.field == "textBounds") redrawn.push_back(a.node);
  });
  const auto sent = [&](double now) {
    redrawn.clear();
    ctx.tick(now);
    return redrawn;
  };
  using Nodes = std::vector<const X3DNode *>;
  CHECK(sent(0).size() == 4);
  CHECK(sent(1).empty());

  ctx.postEvent(shared.get(), "size", std::any(2.0f));
  CHECK(sent(2) == Nodes{texts[0].get(), texts[2].get()});
  ctx.postEvent(texts[3].get(), "string", std::any(std::vector<std::string>{"long"}));
  CHECK(sent(3) == Nodes{texts[3].get()});
  // A Text that changed style follows the new one, and no longer the old one.
  ctx.postEvent(texts[2].get(), "fontStyle", std::any(std::shared_ptr<X3DNode>(other)));
  CHECK(sent(4) == Nodes{texts[2].get()});
  ctx.postEvent(shared.get(), "size", std::any(3.0f));
  CHECK(sent(5) == Nodes{texts[0].get()});
  ctx.postEvent(other.get(), "size", std::any(3.0f));
  CHECK(sent(6) == Nodes{texts[1].get(), texts[2].get()});
}
