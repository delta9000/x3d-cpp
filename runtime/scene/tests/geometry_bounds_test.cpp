#include "GeoFrame.hpp"
#include "GeometryBounds.hpp"
#include "MeshBuilder.hpp"
#include "BoundsSystem.hpp"
#include "TransformSystem.hpp"
#include "TextExtract.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "X3DScene.hpp"
#include "X3DDocument.hpp"
#include <any>
#include "doctest/doctest.h"
#include "scene_test_helpers.hpp"
#include <cmath>
#include <memory>
#include <vector>
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using x3d::test::setF;
using x3d::test::feq;

TEST_CASE("geometry bounds") {
  auto box = createX3DNode("Box");
  setF(box, "size", std::any(SFVec3f{2,4,6}));
  Aabb b = localGeometryBounds(box.get(), geo::builtinProjection());
  CHECK((feq(b.min.x,-1) && feq(b.max.y,2) && feq(b.max.z,3)));

  auto sph = createX3DNode("Sphere");
  setF(sph, "radius", std::any(2.5f));
  Aabb s = localGeometryBounds(sph.get(), geo::builtinProjection());
  CHECK((feq(s.min.x,-2.5f) && feq(s.max.z,2.5f)));

  auto cyl = createX3DNode("Cylinder");
  setF(cyl, "radius", std::any(1.0f)); setF(cyl, "height", std::any(10.0f));
  Aabb c = localGeometryBounds(cyl.get(), geo::builtinProjection());
  CHECK((feq(c.min.x,-1) && feq(c.max.y,5) && feq(c.min.y,-5)));

  // IndexedFaceSet with a Coordinate -> AABB over the points of its faces
  auto ifs = createX3DNode("IndexedFaceSet");
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(std::vector<SFVec3f>{{0,0,0},{1,2,3},{-1,-1,0}}));
  setF(ifs, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
  CHECK(localGeometryBounds(ifs.get(), geo::builtinProjection()).empty); // no faces
  setF(ifs, "coordIndex", std::any(std::vector<int>{0, 1, 2}));
  Aabb m = localGeometryBounds(ifs.get(), geo::builtinProjection());
  CHECK((feq(m.min.x,-1) && feq(m.min.y,-1) && feq(m.max.y,2) && feq(m.max.z,3)));

  // unknown / empty geometry -> empty
  auto txt = createX3DNode("WorldInfo"); // not geometry
  CHECK((localGeometryBounds(txt.get(), geo::builtinProjection()).empty));

  // ElevationGrid: x in [0,(xDim-1)*xSp], z in [0,(zDim-1)*zSp], y over height.
  auto eg = createX3DNode("ElevationGrid");
  setF(eg, "xDimension", std::any(3)); setF(eg, "zDimension", std::any(2));
  setF(eg, "xSpacing", std::any(2.0f)); setF(eg, "zSpacing", std::any(5.0f));
  setF(eg, "height", std::any(std::vector<float>{0,1,2,3,4,5}));
  Aabb g = localGeometryBounds(eg.get(), geo::builtinProjection());
  CHECK((feq(g.min.x,0) && feq(g.max.x,4) && feq(g.max.z,5) && feq(g.min.y,0) && feq(g.max.y,5)));

  // Extrusion: conservative spine±maxSectionRadius. Square section radius ~1.414,
  // spine along y from 0..10.
  auto ex = createX3DNode("Extrusion");
  setF(ex, "crossSection", std::any(std::vector<SFVec2f>{{1,1},{-1,1},{-1,-1},{1,-1},{1,1}}));
  setF(ex, "spine", std::any(std::vector<SFVec3f>{{0,0,0},{0,10,0}}));
  Aabb x = localGeometryBounds(ex.get(), geo::builtinProjection());
  CHECK((!x.empty && x.max.y >= 10.0f && x.max.x >= 1.0f && x.min.x <= -1.0f));

  // Text: non-empty, and shrinks to maxExtent when set.
  auto te = createX3DNode("Text");
  setF(te, "string", std::any(std::vector<std::string>{"hello","world"}));
  Aabb tb = localGeometryBounds(te.get(), geo::builtinProjection());
  CHECK((!tb.empty));
  setF(te, "maxExtent", std::any(3.0f));
  Aabb tb2 = localGeometryBounds(te.get(), geo::builtinProjection());
  CHECK((tb2.size().x <= 6.01f)); // width capped by 2*maxExtent (symmetric box)

  // sibling: a GeoCoordinate coord (MFVec3d) must yield real bounds, not
  // an empty AABB (it was read as MFVec3f and silently dropped).
  auto gifs = createX3DNode("IndexedFaceSet");
  auto gcoord = createX3DNode("GeoCoordinate");
  setF(gcoord, "geoSystem", std::any(std::vector<std::string>{"GC"}));
  setF(gcoord, "point",
       std::any(std::vector<SFVec3d>{{0, 0, 0}, {2, 4, 6}, {-1, -1, 0}}));
  setF(gifs, "coord", std::any(std::shared_ptr<X3DNode>(gcoord)));
  setF(gifs, "coordIndex", std::any(std::vector<int>{0, 1, 2, -1}));
  Aabb gm = localGeometryBounds(gifs.get(), geo::builtinProjection());
  CHECK((feq(gm.min.x, -1) && feq(gm.max.y, 4) && feq(gm.max.z, 6)));

  // GeoElevationGrid (SFDouble spacing, MFDouble height): bounds from the
  // double-precision grid, not the float default.
  auto geg = createX3DNode("GeoElevationGrid");
  setF(geg, "xDimension", std::any(3));
  setF(geg, "zDimension", std::any(2));
  setF(geg, "xSpacing", std::any(SFDouble{2.0}));
  setF(geg, "zSpacing", std::any(SFDouble{5.0}));
  setF(geg, "height", std::any(MFDouble{0, 1, 2, 3, 4, 5}));
  Aabb gg = localGeometryBounds(geg.get(), geo::builtinProjection());
  CHECK((!gg.empty && gg.max.x > gg.min.x && gg.max.z > gg.min.z));

  // NurbsCurve / NurbsPatchSurface: AABB over control points (convex hull).
  SUBCASE("NURBS bounds cover the control points") {
    auto cc = createX3DNode("Coordinate");
    setF(cc, "point", std::any(std::vector<SFVec3f>{{-2,0,0},{0,5,0},{3,0,1}}));
    auto nc = createX3DNode("NurbsCurve");
    setF(nc, "controlPoint", std::any(std::shared_ptr<X3DNode>(cc)));
    Aabb b = localGeometryBounds(nc.get(), geo::builtinProjection());
    CHECK((feq(b.min.x,-2) && feq(b.max.x,3) && feq(b.max.y,5) && feq(b.max.z,1)));

    auto cs = createX3DNode("Coordinate");
    setF(cs, "point", std::any(std::vector<SFVec3f>{{0,0,0},{1,0,0},{0,1,4}}));
    auto np = createX3DNode("NurbsPatchSurface");
    setF(np, "controlPoint", std::any(std::shared_ptr<X3DNode>(cs)));
    Aabb p = localGeometryBounds(np.get(), geo::builtinProjection());
    CHECK((feq(p.min.x,0) && feq(p.max.x,1) && feq(p.max.y,1) && feq(p.max.z,4)));
  }
}

// Exact Text bounds via FontMetrics.
// A fake FontMetrics with known, non-uniform advances: 'W' -> 1.0 em, else 0.5.

static FontMetrics fakeMetrics() {
  return [](const FontKey &k) -> GlyphResult {
    const float adv = (k.codepoint == 'W') ? 1.0f : 0.5f;
    return GlyphResult::makeReady(GlyphMetrics{adv, false, 0.f, 0.f, 0.f, 0.f});
  };
}
static Aabb aabbOfPositions(const MeshData &m) {
  Aabb a;
  for (const auto &p : m.positions) a.expand(p);
  return a;
}
static bool contains(const Aabb &outer, const Aabb &inner) {
  return !outer.empty && !inner.empty &&
         outer.min.x <= inner.min.x + 1e-4f && outer.min.y <= inner.min.y + 1e-4f &&
         outer.max.x >= inner.max.x - 1e-4f && outer.max.y >= inner.max.y - 1e-4f;
}

TEST_CASE("geometry bounds leave out points that are not drawn") {
  // Points 0 to 3 are a unit square, 4 and 5 are far away.
  const std::vector<SFVec3f> points{{0,0,0}, {1,0,0}, {1,1,0}, {0,1,0}, {1000,1000,1000}, {-50,0,0}};
  struct Case { const char *type, *field; std::vector<int> value; std::size_t points; bool empty; };
  for (const auto &c : {
           Case{"IndexedFaceSet", "coordIndex", {0, 1, 2, 3, -1}, 6, false},
           Case{"IndexedFaceSet", "coordIndex", {4, 5, -1, 0, 1, 2, 3}, 6, false}, // two corners are no face
           Case{"IndexedFaceSet", "coordIndex", {0, 1, 2, 3, 99, -1}, 6, false},
           Case{"IndexedFaceSet", "coordIndex", {}, 6, true},
           Case{"IndexedLineSet", "coordIndex", {4, -1, 0, 1, 2, 3, -1, 5}, 6, false},
           Case{"IndexedTriangleSet", "index", {0, 1, 2, 2, 3, 0, 4, 5}, 6, false},
           Case{"IndexedQuadSet", "index", {0, 1, 2, 3, 4, 5}, 6, false},
           Case{"IndexedTriangleFanSet", "index", {0, 1, 2, 3, -1, 4, 5}, 6, false},
           Case{"IndexedTriangleStripSet", "index", {0, 1, 3, 2, -1, 4}, 6, false},
           Case{"LineSet", "vertexCount", {4}, 6, false},
           Case{"TriangleFanSet", "fanCount", {4}, 6, false},
           Case{"TriangleStripSet", "stripCount", {-2, 4}, 6, false},
           Case{"QuadSet", nullptr, {}, 6, false},
           Case{"TriangleSet", nullptr, {}, 5, false}}) {
    CAPTURE(c.type);
    auto coord = createX3DNode("Coordinate");
    setF(coord, "point", std::any(std::vector<SFVec3f>(points.begin(), points.begin() + static_cast<std::ptrdiff_t>(c.points))));
    auto geometry = createX3DNode(c.type);
    setF(geometry, "coord", std::any(std::shared_ptr<X3DNode>(coord)));
    if (c.field) setF(geometry, c.field, std::any(c.value));
    const Aabb box = localGeometryBounds(geometry.get(), geo::builtinProjection());
    REQUIRE(box.empty == c.empty);
    if (!c.empty) {
      CHECK(box.min == SFVec3f{0, 0, 0});
      CHECK(box.max == SFVec3f{1, 1, 0});
    }
  }
}

TEST_CASE("text_bounds_fontmetrics") {
  // Two-line Text, size=1 spacing=1, justify MIDDLE MIDDLE. Known advances:
  // line "W0" = 1.5, line "WW" = 2.0.
  auto text = createX3DNode("Text");
  setF(text, "string", std::any(std::vector<std::string>{"W0", "WW"}));
  auto fstyle = createX3DNode("FontStyle");
  setF(fstyle, "justify",
       std::any(std::vector<JustifyChoices>{JustifyChoices::MIDDLE, JustifyChoices::MIDDLE}));
  setF(text, "fontStyle", std::any(std::shared_ptr<X3DNode>(fstyle)));

  const FontMetrics fm = fakeMetrics();

  // Without metrics: the conservative heuristic is unchanged (pinned).
  Aabb h = localGeometryBounds(text.get(), geo::builtinProjection());
  CHECK((!h.empty));
  CHECK((feq(h.min.x, -1.2f) && feq(h.max.x, 1.2f))); // longest=2 * size * 0.6
  CHECK((feq(h.min.y, -2.0f) && feq(h.max.y, 2.0f))); // 2 lines * size * spacing

  // With metrics: exact glyph extents (the layout's own extent).
  Aabb b = localGeometryBounds(text.get(), geo::builtinProjection(), fm);
  CHECK((feq(b.min.x, -1.0f) && feq(b.max.x, 1.0f)));
  CHECK((feq(b.min.y, -1.0f) && feq(b.max.y, 1.0f)));

  // Culling safety: the bound must CONTAIN every rendered glyph.
  const MeshData mesh = buildTextMesh(*text, fm);
  CHECK((contains(b, aabbOfPositions(mesh))));

  // And it must equal the layout's glyph extent (not over-bound either).
  std::string family, style;
  const FontStyleParams fsp = readFontStyleParams(*text, family, style);
  const TextParams tp = readTextParams(*text);
  const TextLayoutResult layout =
      computeTextLayout(fsp, tp, makeLayoutMetricsAdapter(fm, family, style));
  const TextExtent2D ext = textLayoutExtent(fsp, layout);
  CHECK((feq(b.min.x, ext.minX) && feq(b.max.x, ext.maxX)));
  CHECK((feq(b.min.y, ext.minY) && feq(b.max.y, ext.maxY)));

  // BoundsSystem threads its injected FontMetrics into the Text bound.
  auto shape = createX3DNode("Shape");
  setF(shape, "geometry", std::any(std::shared_ptr<X3DNode>(text)));
  Scene scene;
  scene.addRootNode(shape);
  TransformSystem ts;
  ts.buildIndex(scene);
  BoundsSystem bs;
  bs.setFontMetrics(fakeMetrics());
  bs.buildBounds(scene, ts);
  Aabb s = bs.localBounds(shape.get());
  CHECK((feq(s.min.x, -1.0f) && feq(s.max.x, 1.0f)));
  CHECK((feq(s.min.y, -1.0f) && feq(s.max.y, 1.0f)));
}

TEST_CASE("Text uses font ascent and descent for layout, outputs and advance-cell quads") {
  const FontMetrics fm = [](const FontKey& k) {
    if (k.codepoint == U'?') return GlyphResult::makeFailed();
    GlyphMetrics glyph;
    glyph.advanceEm = 0.75f;
    glyph.ascent = 1.0625f;
    glyph.descent = -0.4375f;
    return GlyphResult::makeReady(glyph);
  };
  auto font = createX3DNode("FontStyle");
  auto text = createX3DNode("Text");
  setF(font, "size", 2.0f);
  setF(font, "spacing", 0.75f);
  setF(text, "fontStyle", font);
  setF(text, "string", MFString{"?AB", "C"});

  // At size 2, each Ready glyph advances by 1.5. Each line's extent on
  // the minor axis is [-0.875, 2.125] from its baseline, and the baseline
  // pitch is 1.5. The major extent is 3 and the minor extent is 4.5.
  const auto minOnAxis = [](JustifyChoices justify, bool increasing, float extent) {
    if (justify == JustifyChoices::MIDDLE) return -extent / 2.0f;
    return (justify == JustifyChoices::BEGIN) == increasing ? 0.0f : -extent;
  };
  for (const bool horizontal : {true, false}) {
    setF(font, "horizontal", horizontal);
    for (const bool leftToRight : {true, false}) {
      setF(font, "leftToRight", leftToRight);
      for (const bool topToBottom : {true, false}) {
        setF(font, "topToBottom", topToBottom);
        for (const auto justify : {JustifyChoices::BEGIN,
                                  JustifyChoices::MIDDLE,
                                  JustifyChoices::END}) {
          CAPTURE(horizontal);
          CAPTURE(leftToRight);
          CAPTURE(topToBottom);
          CAPTURE(static_cast<int>(justify));
          setF(font, "justify", std::vector<JustifyChoices>{justify, justify});

          const bool majorIncreasing = horizontal ? leftToRight : !topToBottom;
          const bool minorIncreasing = horizontal ? !topToBottom : leftToRight;
          const float majorMin = minOnAxis(justify, majorIncreasing, 3.0f);
          const float minorMin = minOnAxis(justify, minorIncreasing, 4.5f);
          const float minX = horizontal ? majorMin : minorMin;
          const float minY = horizontal ? minorMin : majorMin;
          const float width = horizontal ? 3.0f : 4.5f;
          const float height = horizontal ? 4.5f : 3.0f;

          TextLayoutResult layout;
          const auto mesh = buildTextMesh(*text, fm, &layout);
          REQUIRE(mesh.positions.size() == 12);
          CHECK(SFVec2f{layout.textBoundsX, layout.textBoundsY} == SFVec2f{width, height});
          CHECK(SFVec3f{layout.originX, layout.originY, layout.originZ}
                == SFVec3f{minX, minY + height, 0.0f});
          const auto &lines = layout.lineBounds;
          REQUIRE(lines.size() == 2);
          CHECK(SFVec2f{lines[0].width, lines[0].height} == SFVec2f{3.0f, 3.0f});
          CHECK(SFVec2f{lines[1].width, lines[1].height}
                == (horizontal ? SFVec2f{1.5f, 3.0f} : SFVec2f{3.0f, 1.5f}));
          const float firstMinorBaseline = minorIncreasing ? minorMin + 0.875f
                                                           : minorMin + 2.375f;
          for (std::size_t i = 0; i < lines.size(); ++i) {
            const float advance = i == 0 ? 3.0f : 1.5f;
            const float majorStart = minOnAxis(justify, majorIncreasing, advance)
                                   + (majorIncreasing ? 0.0f : advance);
            const float minorBaseline = firstMinorBaseline
                                      + static_cast<float>(i) * (minorIncreasing ? 1.5f : -1.5f);
            CHECK(layout.lineBaselineOrigins[i][horizontal ? 0 : 1] == majorStart);
            CHECK(layout.lineBaselineOrigins[i][horizontal ? 1 : 0] == minorBaseline);
          }

          const auto bounds = localGeometryBounds(text.get(), geo::builtinProjection(), fm);
          const auto rendered = aabbOfPositions(mesh);
          for (const auto& extent : {bounds, rendered}) {
            CHECK_FALSE(extent.empty);
            CHECK(extent.min == SFVec3f{minX, minY, 0.0f});
            CHECK(extent.max == SFVec3f{minX + width, minY + height, 0.0f});
          }
        }
      }
    }
  }
}

TEST_CASE("Text line metrics use the first Ready glyph and probe the face for empty lines") {
  bool probeReady = true;
  unsigned probes = 0;
  const FontMetrics fm = [&](const FontKey& key) {
    if (key.codepoint == U'?') return GlyphResult::makePending();
    if (key.codepoint == U'A') {
      ++probes;
      if (!probeReady) return GlyphResult::makeFailed();
    }
    GlyphMetrics glyph;
    glyph.advanceEm = 0.5f;
    glyph.ascent = key.codepoint == U'Q' ? 1.0f : 1.25f;
    glyph.descent = -0.5f;
    return GlyphResult::makeReady(glyph);
  };
  FontStyleParams style;
  const TextParams text{{"?QB", "", "?"}, {}, 0.0f};
  const auto measure = [&] {
    return computeTextLayout(style, text, makeLayoutMetricsAdapter(fm, "SERIF", "PLAIN"));
  };
  const auto layout = measure();
  CHECK(probes == 1);
  CHECK(layout.lineBounds[0].width == 1.0f);
  CHECK(layout.lineBounds[0].height == 1.5f);
  CHECK(layout.lineBounds[1].height == 1.75f);
  CHECK(layout.lineBounds[2].height == 1.75f);

  probeReady = false;
  const auto fallback = measure();
  CHECK(probes == 2);
  CHECK(fallback.lineBounds[0].height == 1.5f);
  CHECK(fallback.lineBounds[1].height == 1.0f);
  CHECK(fallback.lineBounds[2].height == 1.0f);
}

TEST_CASE("NURBS curve bounds cover weighted control points") {
  // Premultiplied: weight 0.5 puts the hull corner at twice the stored point.
  auto coord = createX3DNode("Coordinate");
  setF(coord, "point", std::any(MFVec3f{{1, 0, 0}, {1, 1, 0}, {0, 1, 0}}));
  auto curve = createX3DNode("NurbsCurve");
  setF(curve, "controlPoint", std::any(coord));
  setF(curve, "weight", std::any(MFDouble{0.5, 0.5, 0.5}));
  auto flat = createX3DNode("NurbsCurve2D");
  setF(flat, "controlPoint", std::any(std::vector<SFVec2d>{{1, 0}, {1, 1}, {0, 1}}));
  setF(flat, "weight", std::any(MFDouble{0.5, 0.5, 0.5}));
  auto swept = createX3DNode("NurbsSweptSurface");
  setF(swept, "crossSectionCurve", std::any(flat));
  setF(swept, "trajectoryCurve", std::any(curve));
  auto swung = createX3DNode("NurbsSwungSurface");
  setF(swung, "profileCurve", std::any(flat));
  setF(swung, "trajectoryCurve", std::any(flat));
  for (const auto &node : {curve, swept, swung}) {
    CAPTURE(node->nodeTypeName());
    const auto mesh = buildLocalMesh(node.get(), geo::builtinProjection());
    REQUIRE_FALSE(mesh.positions.empty());
    const auto box = localGeometryBounds(node.get(), geo::builtinProjection());
    CHECK(contains(box, aabbOfPositions(mesh)));
    CHECK(box.max.z >= aabbOfPositions(mesh).max.z - 1e-4f);
  }
}

TEST_CASE("ElevationGrid bounds infer a missing dimension as the mesh does") {
  auto grid = createX3DNode("ElevationGrid");
  setF(grid, "xDimension", std::any(SFInt32{3}));
  setF(grid, "height", std::any(MFFloat{0, 1, 0, 0, 2, 0}));
  const auto mesh = buildLocalMesh(grid.get(), geo::builtinProjection());
  REQUIRE_FALSE(mesh.positions.empty());
  CHECK(contains(localGeometryBounds(grid.get(), geo::builtinProjection()), aabbOfPositions(mesh)));
}

TEST_CASE("Text bounds without metrics follow the writing direction and length") {
  auto font = createX3DNode("FontStyle");
  setF(font, "horizontal", std::any(false));
  auto text = createX3DNode("Text");
  setF(text, "string", std::any(MFString{"ABCDEFGHIJ"}));
  setF(text, "length", std::any(MFFloat{20}));
  setF(text, "fontStyle", std::any(font));
  const auto mesh = buildLocalMesh(text.get(), geo::builtinProjection());
  REQUIRE_FALSE(mesh.positions.empty());
  CHECK(contains(localGeometryBounds(text.get(), geo::builtinProjection()), aabbOfPositions(mesh)));
}
