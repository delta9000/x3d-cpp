// GeometryBounds.hpp — local-frame AABB of a geometry node, by type dispatch +
// reflection field reads. namespace x3d::runtime.
#ifndef X3D_RUNTIME_GEOMETRY_BOUNDS_HPP
#define X3D_RUNTIME_GEOMETRY_BOUNDS_HPP

#include "Aabb.hpp"
#include "GeoNodes.hpp"
#include "FieldRead.hpp"
#include "FontMetrics.hpp"   // extract::FontMetrics seam
#include "TextLayout.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"
#include <any>
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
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
SFVec3f getVec3fLenient(const X3DNode &n, const char *name, SFVec3f dflt);

// Reads an MFVec3f "point"-style field, also accepting MFVec3d. GeoCoordinate
// points use the supplied world projection; other double points are narrowed.
// Empty if absent or another type.
std::vector<SFVec3f> getPointsLenient(const X3DNode &n, const char *name,
                                    const geo::GeoProjection &projection);

// Reads an SFFloat field, also accepting SFDouble (GeoElevationGrid.xSpacing,
// creaseAngle, etc.) by narrowing to float.
float getFloatLenient(const X3DNode &n, const char *name, float dflt);

// Reads an MFFloat field, also accepting MFDouble (GeoElevationGrid.height) by
// narrowing each element to float. Empty if absent or another type.
std::vector<float> getFloatsLenient(const X3DNode &n, const char *name);

std::shared_ptr<X3DNode> getNode(const X3DNode &n, const char *name);

inline bool hasField(const X3DNode &n, const char *name) { return findField(n, name) != nullptr; }

// The SFNode `geometry` of a Shape-like node. Null when the node has no such
// field or its `geometry` is an MFNode (RigidBody, NurbsSet).
std::shared_ptr<X3DNode> sfGeometry(const X3DNode &n);

// AABB over a Coordinate-like node's "point". Accepts MFVec3f and MFVec3d
// (GeoCoordinate / CoordinateDouble) via getPointsLenient. Empty if none.
Aabb pointsBounds(const std::shared_ptr<X3DNode> &coordNode,
                  const geo::GeoProjection &projection);

// X3DNurbsControlCurveNode "controlPoint" (MFVec2d) as 2D points.
std::vector<SFVec2f> getControlCurvePoints(const std::shared_ptr<X3DNode> &n);

// Geometry2D (§14) local-bounds helpers. The eight 2D nodes carry no `coord`,
// so each needs an explicit arm. The circular primitives get exact bounds from
// the arc's cardinal extremes (angles 0, ±π/2, π) whenever they fall inside the
// swept range, plus both endpoints.

constexpr float kGeom2DPi = 3.14159265358979323846f;

// §14.3.2/§14.3.3: the arc runs CCW from startAngle to endAngle; if endAngle
// is less than startAngle it is increased by 2π. Equal angles, or angles 2π
// or more apart, specify a full circle (§14.3.1, §14.3.2). Returns the CCW sweep in (0, 2π]. MeshBuilder
// uses the same function, so a mesh and its bounds always cover the same arc.
float geom2DArcSweep(float startAngle, float endAngle);

void geom2DExpandArc(Aabb &out, float radius, float startAngle,
                     float sweep);

// Text-layout inputs shared by bounds and TextExtract.hpp so both paths use
// the same FontStyleParams, TextParams, and glyph metrics.

// Split an X3D enum token string on whitespace/quotes/commas (justify is
// "MAJOR" or "MAJOR MINOR"; family/style are MFEnum token lists).
std::vector<std::string> splitTokens(const std::string &s);

std::vector<std::uint32_t> utf8ToCodepoints(const std::string &text);

// FontStyleParams + the resolved (family, style) FontKey triple off the Text
// node's fontStyle child. Spec defaults (§15.4.1) when absent.
extract::FontStyleParams readFontStyleParams(const X3DNode &textNode,
                                             std::string &familyOut,
                                             std::string &styleOut,
                                             std::vector<std::string> *familiesOut = nullptr);

extract::TextParams readTextParams(const X3DNode &textNode);

extract::ShapedTextLines shapeTextLines(const extract::TextParams &text,
                                         const extract::FontStyleParams &style,
                                         const std::string &family, const std::string &face,
                                         const extract::FontShaper &shaper);

// Sum the Ready glyph advances and use the first Ready glyph's font extents.
// An empty line or a line with no Ready glyphs reads the resolved family's
// usual probe once per layout; if unavailable, use the monospace defaults.
extract::FontMetricsCallback makeLayoutMetricsAdapter(
    const extract::FontMetrics &fm, const std::string &family,
    const std::string &style, const std::string &language = {});

} // namespace geombounds

/// Local-frame AABB of a geometry node. Text uses its line layout when
/// FontMetrics `fm` is supplied; otherwise it uses the heuristic.
Aabb localGeometryBoundsImpl(const X3DNode *geom,
                             const geo::GeoProjection &projection,
                             const extract::FontMetrics *fm,
                             const extract::FontShaper &shaper = {});

/// Local-frame AABB of a geometry node. Text uses the conservative heuristic
/// (no font metrics available at this call site).
Aabb localGeometryBounds(const X3DNode *geom,
                         const geo::GeoProjection &projection);

/// Local-frame AABB of a geometry node. The FontMetrics seam gives Text the
/// same advance-cell extents as its rendered layout. Empty `fm` uses the heuristic.
Aabb localGeometryBounds(const X3DNode *geom,
                         const geo::GeoProjection &projection,
                         const extract::FontMetrics &fm,
                         const extract::FontShaper &shaper = {});

} // namespace x3d::runtime
#endif // X3D_RUNTIME_GEOMETRY_BOUNDS_HPP
