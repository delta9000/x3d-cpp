// Points an HAnimSegment, HAnimSite or HAnimHumanoid gives a Coordinate it owns.
#ifndef X3D_RUNTIME_GEOMETRY_COORD_DISPLACERS_HPP
#define X3D_RUNTIME_GEOMETRY_COORD_DISPLACERS_HPP

#include "Aabb.hpp"
#include "CoreTypes.hpp"

#include <vector>

namespace x3d::runtime::geo { class GeoProjection; }

namespace x3d::runtime::extract {

/// Segment and Site displacers (§26.3.1 HAnimDisplacer on an HAnimSegment, or
/// on an X3D 4.1 HAnimSite): when `coordNode` is `owner`'s coord, add every
/// displacer of `owner`, weighted by its current weight, to `points` (that
/// Coordinate's points, in the owner's coordinates). An HAnimHumanoid replaces the
/// points of its skinCoord by its skinBindingCoords (ISO/IEC 19774-1 §6.2).
/// Returns false when `owner` is none of these, `coordNode` is not its coord, or
/// nothing applies (points untouched). Extraction calls this when building a
/// mesh under a Segment, Site or skin; the authored Coordinate is never modified.
bool displaceCoordOwnerPoints(const X3DNode &owner, const X3DNode &coordNode,
                              std::vector<SFVec3f> &points);

/// The box of the points displaceCoordOwnerPoints() gives `geom`'s coord. It
/// holds the displaced mesh.
Aabb displacedPointBounds(const X3DNode &geom, const X3DNode &owner,
                          const geo::GeoProjection &projection);

} // namespace x3d::runtime::extract

#endif
