// Displacers of an HAnimSegment or HAnimSite applied to its Coordinate's points.
#ifndef X3D_RUNTIME_GEOMETRY_COORD_DISPLACERS_HPP
#define X3D_RUNTIME_GEOMETRY_COORD_DISPLACERS_HPP

#include "CoreTypes.hpp"

#include <vector>

namespace x3d::runtime::extract {

/// Segment and Site displacers (§26.3.1 HAnimDisplacer on an HAnimSegment, or
/// on an X3D 4.1 HAnimSite): when `coordNode` is `owner`'s coord, add every
/// displacer of `owner`, weighted by its current weight, to `points` (that
/// Coordinate's points, in the owner's coordinates). Returns false when `owner`
/// is neither node, `coordNode` is not its coord, or no displacer applies
/// (points untouched). Extraction calls this when building a mesh under a
/// Segment or Site; the authored Coordinate is never modified.
bool displaceCoordOwnerPoints(const X3DNode &owner, const X3DNode &coordNode,
                              std::vector<SFVec3f> &points);

} // namespace x3d::runtime::extract

#endif
