#include "GeometryBounds.hpp"

#include "FieldRead.hpp"
#include "GeoNodes.hpp"
#include "GeometryFields.hpp"
#include "Splats.hpp"
#include "Utf8.hpp"
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/IndexedLineSet.hpp"
#include "x3d/nodes/IndexedQuadSet.hpp"
#include "x3d/nodes/IndexedTriangleFanSet.hpp"
#include "x3d/nodes/IndexedTriangleSet.hpp"
#include "x3d/nodes/IndexedTriangleStripSet.hpp"
#include "x3d/nodes/LineSet.hpp"
#include "x3d/nodes/QuadSet.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include "x3d/nodes/TriangleFanSet.hpp"
#include "x3d/nodes/TriangleSet.hpp"
#include "x3d/nodes/TriangleStripSet.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <tuple>
#include <utility>

namespace x3d::runtime {
namespace geombounds {

// Reads an SFVec3f field, also accepting an SFVec3d-typed field (double-precision
// geospatial coordinates — GeoViewpoint.position, GeoOrigin, etc.) by narrowing to
// float. Without this, a plain getField<SFVec3f> on a double field reads the default
// (bound GeoViewpoint pinned to the origin).
SFVec3f getVec3fLenient(const X3DNode &n, const char *name, SFVec3f dflt) {
  SFVec3f f = dflt;
  if (readField(n, name, f) == FieldRead::Ok) return f;
  SFVec3d d{dflt.x, dflt.y, dflt.z};
  if (readField(n, name, d) == FieldRead::Ok)
    return SFVec3f{(float)d.x, (float)d.y, (float)d.z};
  return dflt;
}

// Reads an MFVec3f "point"-style field, also accepting MFVec3d. GeoCoordinate
// points use the supplied world projection; other double points are narrowed.
// Empty if absent or another type.
std::vector<SFVec3f> getPointsLenient(const X3DNode &n, const char *name,
                                      const geo::GeoProjection &projection) {
  std::vector<SFVec3f> f;
  if (readField(n, name, f) == FieldRead::Ok) return f;
  std::vector<SFVec3d> d;
  if (readField(n, name, d) == FieldRead::Ok) {
    // §25.3.1: GeoCoordinate points use the node's own geographic frame.
    if (dynamic_cast<const x3d::nodes::GeoCoordinate *>(&n) != nullptr)
      return geo::toWorld(n, d, nullptr, projection);
    std::vector<SFVec3f> out;
    out.reserve(d.size());
    for (const auto &p : d) out.push_back(SFVec3f{(float)p.x, (float)p.y, (float)p.z});
    return out;
  }
  return {};
}

// Reads an SFFloat field, also accepting SFDouble (GeoElevationGrid.xSpacing,
// creaseAngle, etc.) by narrowing to float.
float getFloatLenient(const X3DNode &n, const char *name, float dflt) {
  float f = dflt;
  if (readField(n, name, f) == FieldRead::Ok) return f;
  double d = dflt;
  if (readField(n, name, d) == FieldRead::Ok) return (float)d;
  return dflt;
}

// Reads an MFFloat field, also accepting MFDouble (GeoElevationGrid.height) by
// narrowing each element to float. Empty if absent or another type.
std::vector<float> getFloatsLenient(const X3DNode &n, const char *name) {
  std::vector<float> f;
  if (readField(n, name, f) == FieldRead::Ok) return f;
  std::vector<double> d;
  if (readField(n, name, d) == FieldRead::Ok) {
    f.reserve(d.size());
    for (double v : d) f.push_back(static_cast<float>(v));
    return f;
  }
  return {};
}

std::shared_ptr<X3DNode> getNode(const X3DNode &n, const char *name) {
  return getField<std::shared_ptr<X3DNode>>(n, name, nullptr);
}

bool hasField(const X3DNode &n, const char *name) { return findField(n, name) != nullptr; }

std::shared_ptr<X3DNode> sfGeometry(const X3DNode &n) {
  std::shared_ptr<X3DNode> geometry;
  return readField(n, "geometry", geometry) == FieldRead::Ok ? geometry : nullptr;
}

namespace {

// AABB over a Coordinate-like node's "point". Accepts MFVec3f and MFVec3d
// (GeoCoordinate / CoordinateDouble) via getPointsLenient. Empty if none.
Aabb pointsBounds(const std::shared_ptr<X3DNode> &coordNode,
                  const geo::GeoProjection &projection) {
  Aabb r;
  if (!coordNode) return r;
  auto pts = getPointsLenient(*coordNode, "point", projection);
  for (const auto &p : pts) r.expand(p);
  return r;
}

// The index list of a geometry node that has one, and the least indices it
// draws: `group` at a time, or a run of at least `group` between negative ones.
struct IndexList {
  const MFInt32 *indices = nullptr;
  std::size_t group = 0;
  bool runs = false;
};

IndexList indexList(const X3DNode &geom) {
  using namespace x3d::nodes;
  if (const auto *n = dynamic_cast<const IndexedFaceSet *>(&geom)) return {&n->getCoordIndex(), 3, true};
  if (const auto *n = dynamic_cast<const IndexedLineSet *>(&geom)) return {&n->getCoordIndex(), 2, true};
  if (const auto *n = dynamic_cast<const IndexedTriangleSet *>(&geom)) return {&n->getIndex(), 3, false};
  if (const auto *n = dynamic_cast<const IndexedQuadSet *>(&geom)) return {&n->getIndex(), 4, false};
  if (const auto *n = dynamic_cast<const IndexedTriangleFanSet *>(&geom)) return {&n->getIndex(), 3, true};
  if (const auto *n = dynamic_cast<const IndexedTriangleStripSet *>(&geom)) return {&n->getIndex(), 3, true};
  return {};
}

// How many points, from the first, a geometry without indices can draw.
std::size_t drawnPoints(const X3DNode &geom, std::size_t count) {
  using namespace x3d::nodes;
  if (dynamic_cast<const TriangleSet *>(&geom)) return count - count % 3;
  if (dynamic_cast<const QuadSet *>(&geom)) return count - count % 4;
  const MFInt32 *runs = nullptr;
  if (const auto *n = dynamic_cast<const LineSet *>(&geom)) runs = &n->getVertexCount();
  else if (const auto *n = dynamic_cast<const TriangleFanSet *>(&geom)) runs = &n->getFanCount();
  else if (const auto *n = dynamic_cast<const TriangleStripSet *>(&geom)) runs = &n->getStripCount();
  if (!runs) return count;
  std::size_t drawn = 0;
  for (const int run : *runs) {
    drawn += std::min(static_cast<std::size_t>(std::max(run, 0)), count - drawn);
    if (drawn == count) break;
  }
  return drawn;
}

// AABB of the points that a geometry node draws. Exporters share one Coordinate
// between many shapes, and each has the extent of its own part.
Aabb coordBounds(const X3DNode &geom, const geo::GeoProjection &projection) {
  Aabb box;
  const auto coord = getNode(geom, "coord");
  if (!coord) return box;
  const auto points = getPointsLenient(*coord, "point", projection);
  const auto [indices, group, runs] = indexList(geom);
  if (!indices) {
    for (std::size_t i = 0, count = drawnPoints(geom, points.size()); i < count; ++i) box.expand(points[i]);
    return box;
  }
  const auto expand = [&, &indices = indices](std::size_t first, std::size_t last) {
    for (; first < last; ++first)
      if (const int i = (*indices)[first]; i >= 0 && static_cast<std::size_t>(i) < points.size())
        box.expand(points[static_cast<std::size_t>(i)]);
  };
  if (!runs) {
    expand(0, indices->size() - indices->size() % group);
    return box;
  }
  for (std::size_t first = 0; first < indices->size();) {
    std::size_t last = first;
    while (last < indices->size() && (*indices)[last] >= 0) ++last;
    if (last - first >= group) expand(first, last);
    first = last + 1;
  }
  return box;
}

// Split an X3D enum token string on whitespace/quotes/commas (justify is
// "MAJOR" or "MAJOR MINOR"; family/style are MFEnum token lists).
std::vector<std::string> splitTokens(const std::string &s) {
  std::vector<std::string> out;
  std::string cur;
  for (char c : s) {
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',' || c == '"') {
      if (!cur.empty()) { out.push_back(cur); cur.clear(); }
    } else {
      cur.push_back(c);
    }
  }
  if (!cur.empty()) out.push_back(cur);
  return out;
}

} // namespace

// Geometry2D (§14) local-bounds helpers. The eight 2D nodes carry no `coord`,
// so each needs an explicit arm. The circular primitives get exact bounds from
// the arc's cardinal extremes (angles 0, ±π/2, π) whenever they fall inside the
// swept range, plus both endpoints.

float geom2DArcSweep(float startAngle, float endAngle) {
  const float twoPi = 2.0f * kGeom2DPi;
  if (startAngle == endAngle) return twoPi;
  float sweep = endAngle - startAngle;
  // Angles 2π or more apart give the whole circle (§14.3.2; Arc2D read the
  // same way), as does a nonfinite difference of untrusted SFFloats.
  // Float angles authored 2π apart can land a few ulps short of it.
  if (!std::isfinite(sweep) || std::fabs(sweep) >= twoPi - 1e-5f) return twoPi;
  if (sweep < 0.0f) sweep += twoPi;
  return sweep;
}

void geom2DExpandArc(Aabb &out, float radius, float startAngle,
                     float sweep) {
  const float twoPi = 2.0f * kGeom2DPi;
  auto add = [&](float a) {
    out.expand(SFVec3f{radius * std::cos(a), radius * std::sin(a), 0.0f});
  };
  add(startAngle);
  add(startAngle + sweep);
  const float cardinals[4] = {0.0f, 0.5f * kGeom2DPi, kGeom2DPi,
                              -0.5f * kGeom2DPi};
  for (float c : cardinals) {
    float rel = std::fmod(c - startAngle, twoPi);
    if (rel < 0.0f) rel += twoPi;
    if (rel <= sweep + 1e-6f) add(startAngle + rel);
  }
}

void inferGridDimensions(int &xd, int &zd, std::size_t hn) {
  // Some conformance scenes (ConformanceNist ElevationGrid/test_{x,z}Spacing)
  // author only one dimension and leave the other at its 0 default, relying
  // on the renderer to infer it from height.size(). Both are required per
  // spec, but the NIST reference renders expect the inference, so derive the
  // missing dimension from the height array when it divides evenly. An
  // authored dimension of 1 is a grid with no quadrilaterals and stays so.
  if (zd == 0 && xd >= 2 && hn > 0 && hn % static_cast<std::size_t>(xd) == 0)
    zd = static_cast<int>(hn / static_cast<std::size_t>(xd));
  else if (xd == 0 && zd >= 2 && hn > 0 && hn % static_cast<std::size_t>(zd) == 0)
    xd = static_cast<int>(hn / static_cast<std::size_t>(zd));
}

// Text-layout inputs shared by bounds and TextExtract.hpp so both paths use
// the same FontStyleParams, TextParams, and glyph metrics.

std::vector<std::uint32_t> utf8ToCodepoints(const std::string &text) {
  return x3d::codec::utf8::codepoints(text);
}

extract::FontStyleParams readFontStyleParams(const X3DNode &textNode,
                                             std::string &familyOut,
                                             std::string &styleOut,
                                             std::vector<std::string> *familiesOut) {
  extract::FontStyleParams fs; // spec defaults
  familyOut = "SERIF";
  styleOut = "PLAIN";

  auto fsNode = getNode(textNode, "fontStyle");
  if (!fsNode) return fs;

  fs.size = (dynamic_cast<const x3d::nodes::ScreenFontStyle *>(fsNode.get()) != nullptr)
                ? getField<float>(*fsNode, "pointSize", 1.0f)
                : getField<float>(*fsNode, "size", 1.0f);
  fs.spacing = getField<float>(*fsNode, "spacing", 1.0f);
  fs.horizontal = getField<bool>(*fsNode, "horizontal", true);
  fs.leftToRight = getField<bool>(*fsNode, "leftToRight", true);
  fs.topToBottom = getField<bool>(*fsNode, "topToBottom", true);

  const auto jt = splitTokens(::x3d::runtime::enumToken(*fsNode, "justify"));
  if (!jt.empty()) fs.justifyMajor = jt[0];
  if (jt.size() >= 2) fs.justifyMinor = jt[1];

  // Read family as an MFString fallback list (§15.4.1); it has no enum-string accessor.
  // The caller resolves it against FontMetrics with resolveFontFamily.
  const auto fam = getField<std::vector<std::string>>(*fsNode, "family", {});
  if (!fam.empty()) familyOut = fam[0];
  if (familiesOut) *familiesOut = fam;

  const auto sty = splitTokens(::x3d::runtime::enumToken(*fsNode, "style"));
  if (!sty.empty()) styleOut = sty[0];
  fs.language = getField<std::string>(*fsNode, "language", {});

  return fs;
}

extract::TextParams readTextParams(const X3DNode &textNode) {
  extract::TextParams t;
  t.strings = getField<std::vector<std::string>>(textNode, "string", {});
  t.length = getField<std::vector<float>>(textNode, "length", {});
  t.maxExtent = getField<float>(textNode, "maxExtent", 0.0f);
  return t;
}

extract::ShapedTextLines shapeTextLines(const extract::TextParams &text,
                                        const extract::FontStyleParams &style,
                                        const std::string &family, const std::string &face,
                                        const extract::FontShaper &shaper,
                                        const X3DNode *node) {
  extract::ShapedTextLines lines;
  if (!shaper) return lines;
  lines.reserve(text.strings.size());
  for (const auto &line : text.strings) {
    const bool valid = x3d::codec::utf8::firstInvalid(line) == std::string::npos;
    const auto clean = valid ? std::string{} : x3d::codec::utf8::sanitize(line);
    auto shaped = shaper({valid ? line : clean, family, face, style.language,
                          style.horizontal, style.leftToRight, style.topToBottom, node});
    if (shaped && (!std::isfinite(shaped->advanceEm) || shaped->advanceEm < 0 ||
                   !std::isfinite(shaped->ascentEm) || shaped->ascentEm < 0 ||
                   !std::isfinite(shaped->descentEm) || shaped->descentEm > 0))
      shaped.reset();
    lines.push_back(std::move(shaped));
  }
  return lines;
}

// Sum the Ready glyph advances and use the first Ready glyph's font extents.
// An empty line or a line with no Ready glyphs reads the resolved family's
// usual probe once per layout; if unavailable, use the monospace defaults.
extract::FontMetricsCallback makeLayoutMetricsAdapter(
    const extract::FontMetrics &fm, const std::string &family,
    const std::string &style, const std::string &language, const X3DNode *node) {
  return [&fm, family, style, language, node, fallback = std::optional<extract::FontLineExtents>{}](
             const std::string &s, float size) mutable -> std::tuple<float, float, float> {
    float advance = 0.0f;
    std::optional<extract::FontLineExtents> line;
    for (std::uint32_t cp : utf8ToCodepoints(s)) {
      const extract::GlyphResult g = fm(extract::FontKey{family, style, cp, language, node});
      if (!g.ready()) continue;
      advance += g.metrics.advanceEm * size;
      if (!line) line = extract::FontLineExtents{g.metrics.ascent, g.metrics.descent};
    }
    if (!line) {
      if (!fallback) {
        const auto probe = fm(
            extract::FontKey{family, style, extract::kFontFamilyProbe, language, node});
        fallback = probe.ready()
            ? extract::FontLineExtents{probe.metrics.ascent, probe.metrics.descent}
            : extract::FontLineExtents{extract::kMonospaceAscentEm,
                                       extract::kMonospaceDescentEm};
      }
      line = fallback;
    }
    return {advance, line->ascent * size, line->descent * size};
  };
}

} // namespace geombounds

namespace {

/// The box of a primitive about the local origin. The mesh reads a negative
/// dimension as its magnitude, so the box does too.
Aabb centredBox(const SFVec3f &size) {
  if (!std::isfinite(size.x) || !std::isfinite(size.y) || !std::isfinite(size.z)) return {};
  return Aabb::fromCenterSize({0, 0, 0}, {std::fabs(size.x), std::fabs(size.y), std::fabs(size.z)});
}

/// Grow `box` by the hull of rational control points. The bounds path has no
/// MeshBuildOptions, so cover both Euclidean and premultiplied control points
/// for positive weights. False when a control point is not finite. `radius`
/// receives the farthest hull point's distance from the origin.
bool expandControlHull(Aabb &box, const std::vector<SFVec3f> &points, const X3DNode &owner,
                       float *radius = nullptr) {
  const auto add = [&](const SFVec3f &p) {
    box.expand(p);
    if (radius) *radius = std::max(*radius, std::hypot(p.x, p.y, p.z));
  };
  const auto weights = geombounds::getField<MFDouble>(owner, "weight", {});
  for (std::size_t i = 0; i < points.size(); ++i) {
    const auto p = points[i];
    if (!(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)))
      return false;
    add(p);
    if (weights.size() == points.size() && weights[i] > 0) {
      const double w = weights[i];
      if (std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) /
              double(std::numeric_limits<float>::max()) <=
          w)
        add({float(p.x / w), float(p.y / w), float(p.z / w)});
    }
  }
  return true;
}

/// The hull of a NurbsCurve's control points.
Aabb curveHull(const X3DNode &curve, const geo::GeoProjection &projection) {
  Aabb box;
  const auto cp = geombounds::getNode(curve, "controlPoint");
  if (!cp || !expandControlHull(box, geombounds::getPointsLenient(*cp, "point", projection), curve))
    return {};
  return box;
}

/// The hull of an X3DNurbsControlCurveNode's control points, z = 0.
Aabb curveHull2D(const std::shared_ptr<X3DNode> &curve, float *radius = nullptr) {
  Aabb box;
  if (!curve) return box;
  std::vector<SFVec3f> points;
  for (const auto &p : geombounds::getField<std::vector<SFVec2d>>(*curve, "controlPoint", {}))
    points.push_back({static_cast<float>(p.x), static_cast<float>(p.y), 0});
  return expandControlHull(box, points, *curve, radius) ? box : Aabb{};
}

/// Local-frame AABB of a geometry node. Text uses its line layout when
/// FontMetrics `fm` is supplied; otherwise it uses the heuristic.
Aabb localGeometryBoundsImpl(const X3DNode *geom,
                             const geo::GeoProjection &projection,
                             const extract::FontMetrics *fm,
                             const extract::FontShaper &shaper = {}) {
  using geombounds::geom2DArcSweep;
  using geombounds::geom2DExpandArc;
  using geombounds::getField;
  using geombounds::getFloatLenient;
  using geombounds::getFloatsLenient;
  using geombounds::getNode;
  using geombounds::getPointsLenient;
  using geombounds::hasField;
  using geombounds::makeLayoutMetricsAdapter;
  using geombounds::pointsBounds;
  using geombounds::readFontStyleParams;
  using geombounds::readTextParams;
  if (!geom) return {};
  const std::string t = geom->nodeTypeName();

  // X3D 4.1 GaussianSplats: each drawn splat's 3-sigma extent (the splats
  // the render feed draws: as many as the shortest per-splat list).
  if (const auto *g = dynamic_cast<const x3d::nodes::GaussianSplats *>(geom)) {
    const auto &pos = g->getPositions();
    const auto &scales = g->getScales();
    const auto &rot = g->getOrientations();
    const std::size_t n = std::min({pos.size(), scales.size(), rot.size(),
                                    g->getOpacities().size(),
                                    g->getSphericalHarmonicsDegree0Coef0().size()});
    Aabb box;
    for (std::size_t i = 0; i < n; ++i) {
      const double ql = std::sqrt(rot[i].x * rot[i].x + rot[i].y * rot[i].y +
                                  rot[i].z * rot[i].z + rot[i].w * rot[i].w);
      const SFVec4f q = ql > 0 ? SFVec4f{float(rot[i].x / ql), float(rot[i].y / ql),
                                         float(rot[i].z / ql), float(rot[i].w / ql)}
                               : SFVec4f{0, 0, 0, 1};
      const SFVec3f sc{std::max(scales[i].x, 0.0f), std::max(scales[i].y, 0.0f),
                       std::max(scales[i].z, 0.0f)};
      const auto c = extract::splatCovariance(sc, q);
      box.unionWith(Aabb::fromCenterSize(
          pos[i], {6 * std::sqrt(c[0]), 6 * std::sqrt(c[3]), 6 * std::sqrt(c[5])}));
    }
    return box;
  }
  if (t == "Box")
    return centredBox(getField<SFVec3f>(*geom, "size", {2,2,2}));
  // §41.2.1: a volume data node's box, centred on the local origin.
  if (dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(geom) != nullptr)
    return centredBox(getField<SFVec3f>(*geom, "dimensions", {1,1,1}));
  if (t == "Sphere") {
    float r = getField<float>(*geom, "radius", 1.0f);
    return centredBox({2*r, 2*r, 2*r});
  }
  if (t == "Cone") {
    float br = getField<float>(*geom, "bottomRadius", 1.0f);
    float h  = getField<float>(*geom, "height", 2.0f);
    return centredBox({2*br, h, 2*br});
  }
  if (t == "Cylinder") {
    float r = getField<float>(*geom, "radius", 1.0f);
    float h = getField<float>(*geom, "height", 2.0f);
    return centredBox({2*r, h, 2*r});
  }
  // Geometry2D (§14): XY-plane primitives, z = 0.
  if (t == "Arc2D") {
    float r = getField<float>(*geom, "radius", 1.0f);
    if (!(r > 0.0f)) return {};
    float a0 = getField<float>(*geom, "startAngle", 0.0f);
    float a1 = getField<float>(*geom, "endAngle", 1.570796f);
    float sweep = geom2DArcSweep(a0, a1);
    if (!(sweep > 0.0f)) return {};
    Aabb r2; geom2DExpandArc(r2, r, a0, sweep); return r2;
  }
  if (t == "ArcClose2D") {
    float r = getField<float>(*geom, "radius", 1.0f);
    if (!(r > 0.0f)) return {};
    float a0 = getField<float>(*geom, "startAngle", 0.0f);
    float a1 = getField<float>(*geom, "endAngle", 1.570796f);
    float sweep = geom2DArcSweep(a0, a1);
    if (!(sweep > 0.0f)) return {};
    Aabb r2; geom2DExpandArc(r2, r, a0, sweep);
    // A PIE sector includes the centre; a CHORD segment does not.
    if (::x3d::runtime::enumToken(*geom, "closureType", "PIE") != "CHORD")
      r2.expand({0, 0, 0});
    return r2;
  }
  if (t == "Circle2D") {
    float r = getField<float>(*geom, "radius", 1.0f);
    if (!(r > 0.0f)) return {};
    return centredBox({2*r, 2*r, 0});
  }
  if (t == "Disk2D") {
    float ro = getField<float>(*geom, "outerRadius", 1.0f);
    if (!(ro > 0.0f)) return {};
    return centredBox({2*ro, 2*ro, 0});
  }
  if (t == "Polyline2D") {
    Aabb r2;
    for (const auto &p : getField<std::vector<SFVec2f>>(*geom, "lineSegments", {}))
      r2.expand({p.x, p.y, 0.0f});
    return r2;
  }
  if (t == "Polypoint2D") {
    Aabb r2;
    for (const auto &p : getField<std::vector<SFVec2f>>(*geom, "point", {}))
      r2.expand({p.x, p.y, 0.0f});
    return r2;
  }
  if (t == "Rectangle2D") {
    SFVec2f sz = getField<SFVec2f>(*geom, "size", SFVec2f{2.0f, 2.0f});
    return centredBox({sz.x, sz.y, 0.0f});
  }
  if (t == "TriangleSet2D") {
    Aabb r2;
    for (const auto &p : getField<std::vector<SFVec2f>>(*geom, "vertices", {}))
      r2.expand({p.x, p.y, 0.0f});
    return r2;
  }
  if (t == "NurbsCurve")
    return curveHull(*geom, projection);
  if (t == "NurbsPatchSurface" || t == "NurbsTrimmedSurface") {
    Aabb b;
    const auto cp = getNode(*geom, "controlPoint");
    if (!cp || !expandControlHull(b, getPointsLenient(*cp, "point", projection), *geom))
      return {};
    return b;
  }
  // The largest |x| and |y| over a box.
  const auto reach = [](const Aabb &b) {
    return SFVec2f{std::max(std::fabs(b.min.x), std::fabs(b.max.x)),
                   std::max(std::fabs(b.min.y), std::fabs(b.max.y))};
  };
  if (t == "NurbsSweptSurface") {
    // Conservative: inflate the trajectory control hull by the cross-section
    // hull's largest radius (the swept surface lies in trajectory-hull +
    // ball(rmax)).
    const auto trajNode = getNode(*geom, "trajectoryCurve");
    const Aabb traj = trajNode ? curveHull(*trajNode, projection) : Aabb{};
    if (traj.empty) return {};
    float radius = 0.0f;
    curveHull2D(getNode(*geom, "crossSectionCurve"), &radius);
    return traj.grownBy(radius);
  }
  if (t == "NurbsSwungSurface") {
    // S = (px*tx, py, px*ty): y spans the profile height; x/z are bounded by
    // |px|*|t| over both control hulls.
    const Aabb profile = curveHull2D(getNode(*geom, "profileCurve"));
    const Aabb traj = curveHull2D(getNode(*geom, "trajectoryCurve"));
    if (profile.empty || traj.empty) return {};
    const SFVec2f t2 = reach(traj);
    const float px = reach(profile).x;
    Aabb r;
    r.expand({-px * t2.x, profile.min.y, -px * t2.y});
    r.expand({px * t2.x, profile.max.y, px * t2.y});
    return r;
  }
  // Generic mesh: any geometry carrying a Coordinate via "coord" or "controlPoint".
  if (hasField(*geom, "coord")) return geombounds::coordBounds(*geom, projection);
  // Trim-segment controlPoint fields contain UVs. They have no spatial AABB.
  if (const auto *field = findField(*geom, "controlPoint");
      field && field->type == X3DFieldType::SFNode)
    return pointsBounds(getNode(*geom, "controlPoint"), projection);

  if (t == "GeoElevationGrid") {
    // §25.3.2: bound the converted curved lattice, including yScale.
    Aabb r;
    const int xd = getField<int>(*geom, "xDimension", 0);
    const int zd = getField<int>(*geom, "zDimension", 0);
    const auto heights = getField<std::vector<double>>(*geom, "height", {});
    const float scale = getField<float>(*geom, "yScale", 1.0f);
    if (xd <= 0 || zd <= 0 || heights.size() < static_cast<std::size_t>(xd) * zd) return r;
    const geo::GridLattice lattice(*geom, projection);
    for (int j = 0; j < zd; ++j)
      for (int i = 0; i < xd; ++i) {
        SFVec3f p;
        const double h = heights[static_cast<std::size_t>(j) * xd + i] * scale;
        if (lattice.toWorld(i, j, h, p)) r.expand(p);
      }
    return r;
  }
  if (t == "ElevationGrid") {
    // Grid bounds use dimensions*spacing in x/z and the authored height range in y.
    int xd = getField<int>(*geom, "xDimension", 0);
    int zd = getField<int>(*geom, "zDimension", 0);
    // GeoElevationGrid spacing/height are SFDouble/MFDouble; read leniently.
    float xs = getFloatLenient(*geom, "xSpacing", 1.0f);
    float zs = getFloatLenient(*geom, "zSpacing", 1.0f);
    auto hs = getFloatsLenient(*geom, "height");
    geombounds::inferGridDimensions(xd, zd, hs.size());
    Aabb r;
    if (xd > 0 && zd > 0) {
      float ymin = 0, ymax = 0;
      bool first = true;
      for (float h : hs) { if (first){ymin=ymax=h;first=false;} else {ymin=std::min(ymin,h);ymax=std::max(ymax,h);} }
      r.expand({0, ymin, 0});
      r.expand({(xd-1)*xs, ymax, (zd-1)*zs});
    }
    return r;
  }
  if (t == "Extrusion") {
    // Conservative: AABB over spine points, expanded by the max cross-section
    // radius (scaled). Over-bounds safely without the spine-aligned-frame math.
    auto spine = getField<std::vector<SFVec3f>>(*geom, "spine", {});
    auto sect  = getField<std::vector<SFVec2f>>(*geom, "crossSection", {});
    auto scale = getField<std::vector<SFVec2f>>(*geom, "scale", {});
    float maxS = 1.0f;
    for (const auto &s : scale) maxS = std::max(maxS, std::max(std::fabs(s.x), std::fabs(s.y)));
    float rad = 0.0f;
    for (const auto &p : sect) rad = std::max(rad, std::sqrt(p.x*p.x + p.y*p.y));
    rad *= maxS;
    Aabb r;
    for (const auto &p : spine) {
      r.expand({p.x - rad, p.y - rad, p.z - rad});
      r.expand({p.x + rad, p.y + rad, p.z + rad});
    }
    return r;
  }
  if (t == "Text") {
    // Use the same FontStyleParams, TextParams, and per-line metrics as the
    // renderer's layout. The extent covers advance cells; explicit glyph boxes
    // may overhang their cells. With no metrics, use the heuristic below.
    if (fm) { // empty metrics lay out with the stub, as the mesh does
      const auto stub = *fm ? extract::FontMetrics{} : extract::makeMonospaceStub();
      const auto &metrics = *fm ? *fm : stub;
      std::string family, style;
      std::vector<std::string> families;
      const extract::FontStyleParams fsp =
          readFontStyleParams(*geom, family, style, &families);
      family = extract::resolveFontFamily(families, style, metrics, extract::kFontFamilyProbe,
                                          fsp.language, geom); // §15.4.1
      const extract::TextParams tp = readTextParams(*geom);
      const auto shaped = geombounds::shapeTextLines(tp, fsp, family, style, shaper, geom);
      auto layout = extract::layoutTextLines(fsp, tp,
          makeLayoutMetricsAdapter(metrics, family, style, fsp.language, geom), shaped);
      if (!layout.lineBounds.empty()) {
        Aabb r;
        if (shaped.empty()) {
          const auto ext = extract::textLayoutExtent(fsp, layout);
          r.expand({ext.minX, ext.minY, 0.0f});
          r.expand({ext.maxX, ext.maxY, 0.0f});
        } else {
          extract::includeShapedInk(fsp, layout, shaped);
          r.expand({layout.originX, layout.originY - layout.textBoundsY, 0.0f});
          r.expand({layout.originX + layout.textBoundsX, layout.originY, 0.0f});
        }
        return r;
      }
      // With no laid-out glyphs, fall back to the conservative estimate.
    }
    // Without font metrics, estimate width from the longest scalar count
    // times size * 0.6, capped by maxExtent;
    // height ~ one line of `size` plus size * spacing per further line. Centered box (justification-agnostic).
    auto strs = getField<std::vector<std::string>>(*geom, "string", {});
    std::string family, style;
    const extract::FontStyleParams font = readFontStyleParams(*geom, family, style);
    const float size = font.size > 0.0f ? font.size : 1.0f;
    const float spacing = font.spacing >= 0.0f ? font.spacing : 1.0f;
    // An authored length replaces the natural advance of its line, and vertical
    // text advances along y.
    const auto lengths = getField<std::vector<float>>(*geom, "length", {});
    float width = 0.0f;
    for (std::size_t i = 0; i < strs.size(); ++i)
      width = std::max(width, i < lengths.size() && lengths[i] > 0.0f
                                  ? lengths[i]
                                  : static_cast<float>(x3d::codec::utf8::codepointCount(strs[i])) *
                                        size * 0.6f);
    float maxExtent = getField<float>(*geom, "maxExtent", 0.0f);
    if (maxExtent > 0.0f) width = std::min(width, maxExtent);
    float height = (static_cast<float>(strs.empty() ? 0 : strs.size() - 1) * spacing + 1.0f) * size;
    if (width <= 0.0f && height <= 0.0f) return {};
    if (!font.horizontal) std::swap(width, height);
    Aabb r;
    r.expand({-width, -height, 0});
    r.expand({ width,  height, 0});
    return r;
  }

  // Long-tail types not yet handled return empty.
  return {};
}

} // namespace

Aabb localGeometryBounds(const X3DNode *geom,
                         const geo::GeoProjection &projection) {
  return localGeometryBoundsImpl(geom, projection, nullptr);
}

Aabb localGeometryBounds(const X3DNode *geom,
                         const geo::GeoProjection &projection,
                         const extract::FontMetrics &fm,
                         const extract::FontShaper &shaper) {
  return localGeometryBoundsImpl(geom, projection, &fm, shaper);
}

} // namespace x3d::runtime
