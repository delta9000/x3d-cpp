// Local geometry bounds and the arc and text calculations shared with extraction.
#ifndef X3D_RUNTIME_GEOMETRY_BOUNDS_HPP
#define X3D_RUNTIME_GEOMETRY_BOUNDS_HPP

#include "Aabb.hpp"
#include "CoreTypes.hpp"
#include "FontMetrics.hpp"
#include "GeoFrame.hpp" // The SDK exposes geo::builtinProjection() for standalone bounds.
#include "TextLayout.hpp"
#include "x3d/nodes/GaussianSplats.hpp" // Also exposed through x3d/sdk.hpp.

#include <cstdint>
#include <string>
#include <vector>

namespace x3d::runtime {
namespace geombounds {

constexpr float kGeom2DPi = 3.14159265358979323846f;

// §14.3.2/§14.3.3: the arc runs CCW from startAngle to endAngle; if endAngle
// is less than startAngle it is increased by 2π. Equal angles, or angles 2π
// or more apart, specify a full circle (§14.3.1, §14.3.2). Returns the CCW sweep in (0, 2π]. MeshBuilder
// uses the same function, so a mesh and its bounds always cover the same arc.
float geom2DArcSweep(float startAngle, float endAngle);
void geom2DExpandArc(Aabb &out, float radius, float startAngle, float sweep);

// An ElevationGrid that leaves one dimension at 0 takes it from the height
// count when that divides evenly. The mesh and the bounds share the rule.
void inferGridDimensions(int &xDimension, int &zDimension, std::size_t heights);

std::vector<std::uint32_t> utf8ToCodepoints(const std::string &text);

// FontStyleParams + the resolved (family, style) FontKey triple off the Text
// node's fontStyle child. Spec defaults (§15.4.1) when absent.
extract::FontStyleParams readFontStyleParams(const X3DNode &textNode, std::string &familyOut,
                                             std::string &styleOut,
                                             std::vector<std::string> *familiesOut = nullptr);
extract::TextParams readTextParams(const X3DNode &textNode);
extract::ShapedTextLines shapeTextLines(const extract::TextParams &text,
                                        const extract::FontStyleParams &style,
                                        const std::string &family, const std::string &face,
                                        const extract::FontShaper &shaper,
                                        const X3DNode *node = nullptr);
extract::FontMetricsCallback makeLayoutMetricsAdapter(
    const extract::FontMetrics &fm, const std::string &family,
    const std::string &style, const std::string &language = {}, const X3DNode *node = nullptr);

} // namespace geombounds

/// Local-frame AABB of a geometry node. Text uses the conservative heuristic
/// (no font metrics available at this call site).
Aabb localGeometryBounds(const X3DNode *geom, const geo::GeoProjection &projection);

/// Local-frame AABB of a geometry node. The FontMetrics seam gives Text the
/// same advance-cell extents as its rendered layout. Empty `fm` lays out with
/// makeMonospaceStub(), as buildLocalMesh() does.
Aabb localGeometryBounds(const X3DNode *geom, const geo::GeoProjection &projection,
                         const extract::FontMetrics &fm, const extract::FontShaper &shaper = {});

} // namespace x3d::runtime

#endif // X3D_RUNTIME_GEOMETRY_BOUNDS_HPP
