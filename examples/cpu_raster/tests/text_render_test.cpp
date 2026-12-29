// text_render_test.cpp — Text glyph rendering. Proves the built-in font atlas
// makes Text render as LETTERS (sparse ink within the text's bounding box), not
// the solid filled bar the metrics-only SDK stub produces.
#include "RenderItemRefs.hpp"
#include "SceneExtractor.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"

#include "cpuraster/BuiltinFont.hpp"
#include "cpuraster/Framebuffer.hpp"
#include "cpuraster/SceneRender.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

namespace ex = x3d::runtime::extract;
namespace cr = x3d::cpuraster;
namespace g = x3d::cpuraster::glsl;

static int failures = 0;
#define CHECK(cond)                                                            \
  do {                                                                         \
    if (!(cond)) {                                                             \
      std::fprintf(stderr, "FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond);     \
      ++failures;                                                              \
    }                                                                          \
  } while (0)

// Fill ratio = ink pixels / bounding-box area of the ink (1.0 == solid block).
static double fillRatio(const cr::Framebuffer &fb, int &inkOut) {
  int minx = 1 << 30, miny = 1 << 30, maxx = -1, maxy = -1, ink = 0;
  for (int y = 0; y < fb.height(); ++y)
    for (int x = 0; x < fb.width(); ++x) {
      g::vec4 c = fb.colorAt(x, y);
      if (c.x + c.y + c.z > 0.15f) { // non-black background.
        ++ink;
        if (x < minx) minx = x;
        if (x > maxx) maxx = x;
        if (y < miny) miny = y;
        if (y > maxy) maxy = y;
      }
    }
  inkOut = ink;
  if (maxx < minx) return 0.0;
  double area = double(maxx - minx + 1) * double(maxy - miny + 1);
  return area > 0 ? ink / area : 0.0;
}

int main() {
  const std::string scene = std::string(X3D_CPURASTER_ASSET_DIR) + "/text_smoke.x3d";
  x3d::runtime::X3DDocument doc;
  try {
    doc = x3d::codec::parseFile(scene);
  } catch (const std::exception &e) {
    std::fprintf(stderr, "parse failed: %s\n", e.what());
    return 1;
  }
  x3d::runtime::Scene &sc = doc.getScene();
  x3d::runtime::X3DExecutionContext ctx;
  ctx.buildSceneGraph(sc);
  ctx.buildFrom(sc);
  ctx.tick(0.0);

  // Built-in font metrics into the extractor; atlas bound at draw.
  cr::BuiltinFont fontA = cr::makeBuiltinFont();
  ex::MeshBuildOptions opts;
  opts.fontMetrics = fontA.metrics;
  ex::SceneExtractor extractor(ctx, sc, opts);
  extractor.fullSnapshot();
  CHECK(extractor.itemCount() >= 1);

  bool anyGlyph = false;
  for (ex::RenderItemId id = 0; id < extractor.itemCount(); ++id)
    if (extractor.item(id).mesh->isGlyphMesh) anyGlyph = true;
  CHECK(anyGlyph); // Text produced glyph geometry.

  // WITH the atlas: letters -> sparse ink.
  cr::RenderOptions withFont;
  withFont.width = 256; withFont.height = 96;
  withFont.clearColor = {0, 0, 0};
  withFont.glyphAtlas = &fontA.atlas;
  cr::Framebuffer fbFont = cr::renderScene(ctx, extractor, withFont);
  int inkFont = 0;
  double ratioFont = fillRatio(fbFont, inkFont);

  // without the atlas: the SDK-stub behavior -> solid filled cells (a bar).
  cr::RenderOptions noFont = withFont;
  noFont.glyphAtlas = nullptr;
  cr::Framebuffer fbBar = cr::renderScene(ctx, extractor, noFont);
  int inkBar = 0;
  double ratioBar = fillRatio(fbBar, inkBar);

  std::fprintf(stderr,
               "text: letters ink=%d fill=%.2f | solid-cells ink=%d fill=%.2f\n",
               inkFont, ratioFont, inkBar, ratioBar);

  CHECK(inkFont > 40);          // something rendered.
  CHECK(ratioBar > 0.7);        // stub fills the bbox nearly solid.
  CHECK(ratioFont < 0.55);      // letters leave gaps...
  CHECK(ratioFont < ratioBar - 0.2); // ...markedly sparser than the solid bar.
  CHECK(inkFont < inkBar);      // letters use less ink than filled cells.

  // A glyph's quad samples no ink of its neighbours in the atlas: the edge of a
  // glyph whose own bottom, top, left or right line is empty is clear.
  for (std::uint32_t cp = 33; cp < 127; ++cp) {
    ex::FontKey key;
    key.codepoint = cp;
    const auto glyph = fontA.metrics(key).metrics;
    unsigned columns = 0;
    for (int row = 0; row < 8; ++row) columns |= cr::kFont8x8[cp][row];
    const auto clearLine = [&](g::vec2 a, g::vec2 b) {
      for (int i = 0; i <= 64; ++i) {
        const float t = float(i) / 64.0f;
        if (fontA.atlas.sample({a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t}).w != 0.0f) return false;
      }
      return true;
    };
    if (cr::kFont8x8[cp][7] == 0) CHECK(clearLine({glyph.u0, glyph.v0}, {glyph.u1, glyph.v0}));
    if (cr::kFont8x8[cp][0] == 0) CHECK(clearLine({glyph.u0, glyph.v1}, {glyph.u1, glyph.v1}));
    if (!(columns & 0x01u)) CHECK(clearLine({glyph.u0, glyph.v0}, {glyph.u0, glyph.v1}));
    if (!(columns & 0x80u)) CHECK(clearLine({glyph.u1, glyph.v0}, {glyph.u1, glyph.v1}));
  }

  // §17.2: Text is lit as any surface is. Red glows, green faces the light and
  // blue turns away from it.
  {
    x3d::runtime::X3DDocument lit = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
      <NavigationInfo headlight='false'/><DirectionalLight direction='0 0 -1'/><Viewpoint position='0 0 6'/>
      <Transform translation='-2 1 0'><Shape>
        <Appearance><Material diffuseColor='0 0 0' emissiveColor='1 0 0'/></Appearance><Text string='MM'/>
      </Shape></Transform>
      <Transform translation='-2 0 0'><Shape>
        <Appearance><Material diffuseColor='0 1 0'/></Appearance><Text string='MM'/>
      </Shape></Transform>
      <Transform translation='-2 -1 0' rotation='0 1 0 1.0472'><Shape>
        <Appearance><Material diffuseColor='0 0 1'/></Appearance><Text string='MM'/>
      </Shape></Transform>
    </Scene></X3D>)");
    x3d::runtime::X3DExecutionContext litCtx;
    litCtx.buildSceneGraph(lit.getScene());
    litCtx.buildFrom(lit.getScene());
    litCtx.tick(0.0);
    ex::SceneExtractor litExtractor(litCtx, lit.getScene(), opts);
    litExtractor.fullSnapshot();
    const cr::Framebuffer fb = cr::renderScene(litCtx, litExtractor, withFont);
    float most[3] = {0, 0, 0};
    for (int y = 0; y < fb.height(); ++y)
      for (int x = 0; x < fb.width(); ++x) {
        const g::vec4 c = fb.colorAt(x, y);
        most[0] = std::max(most[0], c.x);
        most[1] = std::max(most[1], c.y);
        most[2] = std::max(most[2], c.z);
      }
    CHECK(most[0] > 0.99f);
    CHECK(most[1] > 0.99f);
    CHECK(std::abs(most[2] - 0.5f) < 0.01f);
  }

  if (failures) { std::fprintf(stderr, "text_render_test: %d failure(s)\n", failures); return 1; }
  std::printf("text_render_test: OK\n");
  return 0;
}
