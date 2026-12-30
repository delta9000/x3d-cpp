// Walks over the placements the current presentation shows, without extraction.
#ifndef X3D_RUNTIME_VISIBLE_PLACEMENTS_HPP
#define X3D_RUNTIME_VISIBLE_PLACEMENTS_HPP

#include "RecursionLimits.hpp"
#include "X3DExecutionContext.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <vector>

namespace x3d::runtime {

using VisiblePlacementVisitor =
    std::function<bool(const extract::PathKey &, const Mat4 &, const X3DNode *, bool)>;

struct VisiblePlacementOptions {
  const Scene *scene = nullptr;     ///< Set: also visit PROTO peers.
  std::optional<std::size_t> view{}; ///< LOD levels of this indexed view.
  const ViewEye *eye = nullptr;     ///< Eye for the active layer.
  WalkBudget budget = WalkBudget(kMaxGraphWalkVisits);
};

/// Calls `visit(path, world, layer, inSkin)` for each node the current view
/// shows; `visit` returns whether to enter its children. Returns false when the
/// budget ran out.
bool visitVisiblePlacements(const X3DExecutionContext &ctx, const VisiblePlacementVisitor &visit,
                            VisiblePlacementOptions options = {});
/// Calls `visit(path, layer, bounds)` with the world bounds of each visible
/// placement that draws something; `visit` returns whether to go on.
using GeometryBoundsVisitor =
    std::function<bool(const extract::PathKey &, const X3DNode *, const Aabb &)>;
void visitGeometryBounds(const X3DExecutionContext &ctx, const Scene &scene,
                         const GeometryBoundsVisitor &visit);
/// Bounds of visual placements for viewAll, before clipping to the camera.
/// With `scene`, PROTO peers count too.
Aabb visibleGeometryBounds(const X3DExecutionContext &ctx, const Scene *scene = nullptr);
std::vector<X3DExecutionContext::SoundInstance> visibleSoundInstances(const X3DExecutionContext &ctx);

} // namespace x3d::runtime

#endif
