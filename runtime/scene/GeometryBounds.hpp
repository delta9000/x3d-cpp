// GeometryBounds.hpp — local-frame AABB of a geometry node, by type dispatch +
// reflection field reads. namespace x3d::runtime.
#ifndef X3D_RUNTIME_GEOMETRY_BOUNDS_HPP
#define X3D_RUNTIME_GEOMETRY_BOUNDS_HPP

#include "Utf8.hpp"
#include "Aabb.hpp"
#include "GeoNodes.hpp"
#include "FieldRead.hpp"     // enumToken — FontStyle enum fields (justify/family/style)
#include "FontMetrics.hpp"   // extract::FontMetrics seam
#include "Splats.hpp"        // extract::splatCovariance (GaussianSplats)
#include "TextLayout.hpp"    // extract::computeTextLayout + textLayoutExtent
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include <algorithm>
#include <any>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <typeinfo>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {
namespace geombounds {

// Outcome of a reflection field read. Distinguishes an absent field
// (returning a default is correct) from a field that is present but stored as a
// different type than requested (a caller-side contract violation — e.g. reading
// an SFVec3d `position` as SFVec3f — which must be surfaced, not silently hidden).
enum class FieldRead { Ok, Absent, TypeMismatch };

// Classify + read field `name` into `out`. `out` is assigned only on Ok.
template <class T>
FieldRead readField(const X3DNode &n, const char *name, T &out) {
  for (const auto &f : n.fields())
    if (f.x3dName == name) {
      if (!f.get) return FieldRead::Absent; // no getter -> treat as absent
      // Borrow the stored value when the field has one of type T: no boxing.
      if (f.view) {
        const FieldView fv = f.view(n);
        if (fv.data && fv.type && *fv.type == typeid(T)) {
          out = *static_cast<const T *>(fv.data);
          return FieldRead::Ok;
        }
      }
      std::any v = f.get(n);
      if (const T *p = std::any_cast<T>(&v)) { out = *p; return FieldRead::Ok; }
      return FieldRead::TypeMismatch;
    }
  return FieldRead::Absent;
}

// Safe reflection read: returns dflt when the field is absent. A field that is
// present but of the wrong type is a programming error (the caller asked for the
// wrong T): assert in debug builds so tests fail loud; in release, degrade to the
// default so production stays graceful. See FieldRead above.
template <class T>
T getField(const X3DNode &n, const char *name, T dflt) {
  switch (readField(n, name, dflt)) {
    case FieldRead::Ok:           return dflt; // readField wrote the value into dflt
    case FieldRead::Absent:       return dflt;
    case FieldRead::TypeMismatch:
      assert(false && "getField: field present but stored type != requested type");
      return dflt;
  }
  return dflt;
}

// Reads an SFVec3f field, also accepting an SFVec3d-typed field (double-precision
// geospatial coordinates — GeoViewpoint.position, GeoOrigin, etc.) by narrowing to
// float. Without this, a plain getField<SFVec3f> on a double field reads the default
// (bound GeoViewpoint pinned to the origin).
inline SFVec3f getVec3fLenient(const X3DNode &n, const char *name, SFVec3f dflt) {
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
inline std::vector<SFVec3f> getPointsLenient(const X3DNode &n, const char *name,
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
inline float getFloatLenient(const X3DNode &n, const char *name, float dflt) {
  float f = dflt;
  if (readField(n, name, f) == FieldRead::Ok) return f;
  double d = dflt;
  if (readField(n, name, d) == FieldRead::Ok) return (float)d;
  return dflt;
}

// Reads an MFFloat field, also accepting MFDouble (GeoElevationGrid.height) by
// narrowing each element to float. Empty if absent or another type.
inline std::vector<float> getFloatsLenient(const X3DNode &n, const char *name) {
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

inline std::shared_ptr<X3DNode> getNode(const X3DNode &n, const char *name) {
  return getField<std::shared_ptr<X3DNode>>(n, name, nullptr);
}

inline bool hasField(const X3DNode &n, const char *name) { return findField(n, name) != nullptr; }

// The SFNode `geometry` of a Shape-like node. Null when the node has no such
// field or its `geometry` is an MFNode (RigidBody, NurbsSet).
inline std::shared_ptr<X3DNode> sfGeometry(const X3DNode &n) {
  std::shared_ptr<X3DNode> geometry;
  return readField(n, "geometry", geometry) == FieldRead::Ok ? geometry : nullptr;
}

// AABB over a Coordinate-like node's "point". Accepts MFVec3f and MFVec3d
// (GeoCoordinate / CoordinateDouble) via getPointsLenient. Empty if none.
inline Aabb pointsBounds(const std::shared_ptr<X3DNode> &coordNode,
                         const geo::GeoProjection &projection) {
  Aabb r;
  if (!coordNode) return r;
  auto pts = getPointsLenient(*coordNode, "point", projection);
  for (const auto &p : pts) r.expand(p);
  return r;
}

// X3DNurbsControlCurveNode "controlPoint" (MFVec2d) as 2D points.
inline std::vector<SFVec2f> getControlCurvePoints(const std::shared_ptr<X3DNode> &n) {
  std::vector<SFVec2f> out;
  if (!n) return out;
  for (const auto &p : getField<std::vector<SFVec2d>>(*n, "controlPoint", {}))
    out.push_back(SFVec2f{(float)p.x, (float)p.y});
  return out;
}

// Geometry2D (§14) local-bounds helpers. The eight 2D nodes carry no `coord`,
// so each needs an explicit arm. The circular primitives get exact bounds from
// the arc's cardinal extremes (angles 0, ±π/2, π) whenever they fall inside the
// swept range, plus both endpoints.

constexpr float kGeom2DPi = 3.14159265358979323846f;

// §14.3.2/§14.3.3: the arc runs CCW from startAngle to endAngle; if endAngle
// is less than startAngle it is increased by 2π. Equal angles, or angles 2π
// or more apart, specify a full circle (§14.3.1, §14.3.2). Returns the CCW sweep in (0, 2π]. MeshBuilder
// uses the same function, so a mesh and its bounds always cover the same arc.
inline float geom2DArcSweep(float startAngle, float endAngle) {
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

inline void geom2DExpandArc(Aabb &out, float radius, float startAngle,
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

// Text-layout inputs shared by bounds and TextExtract.hpp so both paths use
// the same FontStyleParams, TextParams, and glyph metrics.

// Split an X3D enum token string on whitespace/quotes/commas (justify is
// "MAJOR" or "MAJOR MINOR"; family/style are MFEnum token lists).
inline std::vector<std::string> splitTokens(const std::string &s) {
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

inline std::vector<std::uint32_t> utf8ToCodepoints(const std::string &text) {
  return x3d::codec::utf8::codepoints(text);
}

// FontStyleParams + the resolved (family, style) FontKey triple off the Text
// node's fontStyle child. Spec defaults (§15.4.1) when absent.
inline extract::FontStyleParams readFontStyleParams(const X3DNode &textNode,
                                                    std::string &familyOut,
                                                    std::string &styleOut,
    std::vector<std::string> *familiesOut = nullptr) {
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

inline extract::TextParams readTextParams(const X3DNode &textNode) {
  extract::TextParams t;
  t.strings = getField<std::vector<std::string>>(textNode, "string", {});
  t.length = getField<std::vector<float>>(textNode, "length", {});
  t.maxExtent = getField<float>(textNode, "maxExtent", 0.0f);
  return t;
}

inline extract::ShapedTextLines shapeTextLines(const extract::TextParams &text,
                                                const extract::FontStyleParams &style,
                                                const std::string &family, const std::string &face,
                                                const extract::FontShaper &shaper) {
  extract::ShapedTextLines lines;
  if (!shaper) return lines;
  lines.reserve(text.strings.size());
  for (const auto &line : text.strings) {
    const bool valid = x3d::codec::utf8::firstInvalid(line) == std::string::npos;
    const auto clean = valid ? std::string{} : x3d::codec::utf8::sanitize(line);
    auto shaped = shaper({valid ? line : clean, family, face, style.language,
                          style.horizontal, style.leftToRight, style.topToBottom});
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
inline extract::FontMetricsCallback makeLayoutMetricsAdapter(
    const extract::FontMetrics &fm, const std::string &family,
    const std::string &style, const std::string &language = {}) {
  return [&fm, family, style, language, fallback = std::optional<extract::FontLineExtents>{}](
             const std::string &s, float size) mutable -> std::tuple<float, float, float> {
    float advance = 0.0f;
    std::optional<extract::FontLineExtents> line;
    for (std::uint32_t cp : utf8ToCodepoints(s)) {
      const extract::GlyphResult g = fm(extract::FontKey{family, style, cp, language});
      if (!g.ready()) continue;
      advance += g.metrics.advanceEm * size;
      if (!line) line = extract::FontLineExtents{g.metrics.ascent, g.metrics.descent};
    }
    if (!line) {
      if (!fallback) {
        const auto probe = fm(extract::FontKey{family, style, extract::kFontFamilyProbe, language});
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

/// Local-frame AABB of a geometry node. Text uses its line layout when
/// FontMetrics `fm` is supplied; otherwise it uses the heuristic.
inline Aabb localGeometryBoundsImpl(const X3DNode *geom,
                                    const geo::GeoProjection &projection,
                                    const extract::FontMetrics *fm,
                                    const extract::FontShaper &shaper = {}) {
  using geombounds::geom2DArcSweep;
  using geombounds::geom2DExpandArc;
  using geombounds::getControlCurvePoints;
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
    return Aabb::fromCenterSize({0,0,0}, getField<SFVec3f>(*geom, "size", {2,2,2}));
  // §41.2.1: a volume data node's box, centred on the local origin.
  if (dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(geom) != nullptr)
    return Aabb::fromCenterSize({0,0,0}, getField<SFVec3f>(*geom, "dimensions", {1,1,1}));
  if (t == "Sphere") {
    float r = getField<float>(*geom, "radius", 1.0f);
    return Aabb::fromCenterSize({0,0,0}, {2*r, 2*r, 2*r});
  }
  if (t == "Cone") {
    float br = getField<float>(*geom, "bottomRadius", 1.0f);
    float h  = getField<float>(*geom, "height", 2.0f);
    return Aabb::fromCenterSize({0,0,0}, {2*br, h, 2*br});
  }
  if (t == "Cylinder") {
    float r = getField<float>(*geom, "radius", 1.0f);
    float h = getField<float>(*geom, "height", 2.0f);
    return Aabb::fromCenterSize({0,0,0}, {2*r, h, 2*r});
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
    return Aabb::fromCenterSize({0,0,0}, {2*r, 2*r, 0});
  }
  if (t == "Disk2D") {
    float ro = getField<float>(*geom, "outerRadius", 1.0f);
    if (!(ro > 0.0f)) return {};
    return Aabb::fromCenterSize({0,0,0}, {2*ro, 2*ro, 0});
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
    return Aabb::fromCenterSize({0,0,0}, {sz.x, sz.y, 0.0f});
  }
  if (t == "TriangleSet2D") {
    Aabb r2;
    for (const auto &p : getField<std::vector<SFVec2f>>(*geom, "vertices", {}))
      r2.expand({p.x, p.y, 0.0f});
    return r2;
  }
  if (t == "NurbsCurve")
    return pointsBounds(getNode(*geom, "controlPoint"), projection);
  if (t == "NurbsPatchSurface" || t == "NurbsTrimmedSurface") {
    Aabb b;
    const auto cp = getNode(*geom, "controlPoint");
    if (!cp) return b;
    const auto points = getPointsLenient(*cp, "point", projection);
    const auto weights = getField<MFDouble>(*geom, "weight", {});
    for (std::size_t i = 0; i < points.size(); ++i) {
      const auto p = points[i];
      if (!(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)))
        return {};
      b.expand(p);
      // The bounds path has no MeshBuildOptions. Cover both Euclidean and
      // premultiplied control points for positive rational weights.
      if (weights.size() == points.size() && weights[i] > 0) {
        const double w = weights[i];
        if (std::max({std::abs(p.x), std::abs(p.y), std::abs(p.z)}) /
                double(std::numeric_limits<float>::max()) <=
            w)
          b.expand({float(p.x / w), float(p.y / w), float(p.z / w)});
      }
    }
    return b;
  }
  if (t == "NurbsSweptSurface") {
    // Conservative: inflate the trajectory control hull by the cross-section's
    // max radius (the swept surface lies in trajectory-hull ⊕ ball(rmax)).
    auto trajNode = getNode(*geom, "trajectoryCurve");
    const Aabb traj = pointsBounds(trajNode ? getNode(*trajNode, "controlPoint")
                                            : nullptr, projection);
    if (traj.empty) return {};
    float rmax = 0.0f;
    for (const auto &p : getControlCurvePoints(getNode(*geom, "crossSectionCurve")))
      rmax = std::max(rmax, std::sqrt(p.x * p.x + p.y * p.y));
    Aabb r;
    r.expand({traj.min.x - rmax, traj.min.y - rmax, traj.min.z - rmax});
    r.expand({traj.max.x + rmax, traj.max.y + rmax, traj.max.z + rmax});
    return r;
  }
  if (t == "NurbsSwungSurface") {
    // S = (px*tx, py, px*ty): y spans the profile height; x/z are bounded by
    // |px|*|t| over both control hulls.
    const auto pf = getControlCurvePoints(getNode(*geom, "profileCurve"));
    const auto tj = getControlCurvePoints(getNode(*geom, "trajectoryCurve"));
    if (pf.empty() || tj.empty()) return {};
    float pmax = 0.0f, ymin = pf[0].y, ymax = pf[0].y;
    for (const auto &p : pf) {
      pmax = std::max(pmax, std::fabs(p.x));
      ymin = std::min(ymin, p.y);
      ymax = std::max(ymax, p.y);
    }
    float tmax = 0.0f;
    for (const auto &p : tj)
      tmax = std::max(tmax, std::max(std::fabs(p.x), std::fabs(p.y)));
    const float ext = pmax * tmax;
    Aabb r;
    r.expand({-ext, ymin, -ext});
    r.expand({ext, ymax, ext});
    return r;
  }
  // Generic mesh: any geometry carrying a Coordinate via "coord" or "controlPoint".
  if (hasField(*geom, "coord"))
    return pointsBounds(getNode(*geom, "coord"), projection);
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
    for (int j = 0; j < zd; ++j)
      for (int i = 0; i < xd; ++i) {
        SFVec3f p;
        const double h = heights[static_cast<std::size_t>(j) * xd + i] * scale;
        if (geo::toWorld(*geom, geo::gridCoordinate(*geom, i, j, h), p, projection))
          r.expand(p);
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
    if ((fm && *fm) || shaper) {
      const auto stub = fm && *fm ? extract::FontMetrics{} : extract::makeMonospaceStub();
      const auto &metrics = fm && *fm ? *fm : stub;
      std::string family, style;
      std::vector<std::string> families;
      const extract::FontStyleParams fsp =
          readFontStyleParams(*geom, family, style, &families);
      family = extract::resolveFontFamily(families, style, metrics, extract::kFontFamilyProbe,
                                          fsp.language); // §15.4.1
      const extract::TextParams tp = readTextParams(*geom);
      const auto shaped = geombounds::shapeTextLines(tp, fsp, family, style, shaper);
      auto layout = extract::layoutTextLines(fsp, tp,
          makeLayoutMetricsAdapter(metrics, family, style, fsp.language), shaped);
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
    // height ~ lineCount * size * spacing. Centered box (justification-agnostic).
    auto strs = getField<std::vector<std::string>>(*geom, "string", {});
    float size = 1.0f, spacing = 1.0f;
    if (auto fs = getNode(*geom, "fontStyle")) {
      size = getField<float>(*fs, "size", 1.0f);
      spacing = getField<float>(*fs, "spacing", 1.0f);
    }
    std::size_t maxLen = 0;
    for (const auto &s : strs) maxLen = std::max(maxLen, x3d::codec::utf8::codepointCount(s));
    float width = static_cast<float>(maxLen) * size * 0.6f;
    float maxExtent = getField<float>(*geom, "maxExtent", 0.0f);
    if (maxExtent > 0.0f) width = std::min(width, maxExtent);
    float height = static_cast<float>(strs.empty() ? 1 : strs.size()) * size * spacing;
    if (width <= 0.0f && height <= 0.0f) return {};
    Aabb r;
    r.expand({-width, -height, 0});
    r.expand({ width,  height, 0});
    return r;
  }

  // Long-tail types not yet handled return empty.
  return {};
}

/// Local-frame AABB of a geometry node. Text uses the conservative heuristic
/// (no font metrics available at this call site).
inline Aabb localGeometryBounds(const X3DNode *geom,
                                const geo::GeoProjection &projection) {
  return localGeometryBoundsImpl(geom, projection, nullptr);
}

/// Local-frame AABB of a geometry node. The FontMetrics seam gives Text the
/// same advance-cell extents as its rendered layout. Empty `fm` uses the heuristic.
inline Aabb localGeometryBounds(const X3DNode *geom,
                                const geo::GeoProjection &projection,
                                const extract::FontMetrics &fm,
                                const extract::FontShaper &shaper = {}) {
  return localGeometryBoundsImpl(geom, projection, &fm, shaper);
}

} // namespace x3d::runtime
#endif // X3D_RUNTIME_GEOMETRY_BOUNDS_HPP
