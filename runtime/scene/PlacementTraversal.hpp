// The scene children a node places, and the per-placement rules every walk shares.
#ifndef X3D_RUNTIME_PLACEMENT_TRAVERSAL_HPP
#define X3D_RUNTIME_PLACEMENT_TRAVERSAL_HPP

#include "LODSelection.hpp"
#include "RenderItemRefs.hpp"
#include "X3DScene.hpp"

#include <functional>

namespace x3d::runtime {

enum class PlacementBranch { Child, Ordered, Selection, Skin };
using PlacementVisitor = std::function<void(const X3DNode *, PlacementBranch)>;

/// Calls `visit` for the children that `n`, placed at `world` on `path`, draws:
/// the chosen Switch or LOD child, the layers in order, a humanoid's skeleton
/// and skin, else every Placed scene edge.
void visitPlacementChildren(const X3DNode &n, const Mat4 &world, const extract::PathKey &path,
                            const SFVec3f &eye, const ForcedLodLevels &levels,
                            bool emitCollisionProxies, const Scene::InlineScenes &inlines,
                            const PlacementVisitor &visit);

/// §10.4.4: "A value of zero indicates that any child geometry shall not be
/// displayed." True for a transform node whose scale has a zero component.
bool zeroScale(const X3DNode *n);

/// The nearest HAnimSegment or HAnimSite on `path` when `geom`'s coord is that
/// node's coord (the only case its displacers apply, §26.3.1), or the
/// HAnimHumanoid whose skinBindingCoords replace the points of a skin that uses
/// its skinCoord (ISO/IEC 19774-1 §6.2), else null.
const X3DNode *displacingCoordOwner(const X3DNode *geom, const extract::PathKey &path);

/// The HAnimSegment or HAnimSite on `path` that offsets `geom`'s points with
/// displacers (§26.3.1), else null. What picks and collides at this placement
/// is then the displaced surface.
const X3DNode *displacedCoordOwner(const X3DNode *geom, const extract::PathKey &path);

} // namespace x3d::runtime

#endif
