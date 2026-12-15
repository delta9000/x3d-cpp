#ifndef X3D_RUNTIME_LOD_SELECTION_HPP
#define X3D_RUNTIME_LOD_SELECTION_HPP

#include "RenderItem.hpp"

#include <memory>
#include <unordered_map>

namespace x3d::nodes { class LOD; }

namespace x3d::runtime {

using ForcedLodLevels = std::unordered_map<extract::PathKey, int, extract::PathKeyHash>;

// §23.4.3: select the level from distance in the LOD's local frame.
int lodSelectLevel(const x3d::nodes::X3DNode &lod, double distToCenter);

// Distance from the local-frame eye to the LOD center, squared in double so
// coordinates past ~1.8e19 (where a float square overflows to inf) still compare
// correctly against SFFloat ranges.
double lodDistance(const x3d::core::SFVec3f &eyeLocal, const x3d::core::SFVec3f &center);

int lodChildIndex(const x3d::nodes::LOD &lod, const Mat4 &world,
                  const x3d::core::SFVec3f &eyeWorld);

int activeLodChildIndex(const x3d::nodes::LOD &lod, const Mat4 &world,
                       const x3d::core::SFVec3f &eye, const ForcedLodLevels *levels,
                       const extract::PathKey &path);

// §10.4.3 / §23.4.3: rendering traverses only the selected Switch child or
// LOD level (world = the node's world matrix; eyeWorld = viewer position).
std::shared_ptr<x3d::nodes::X3DNode> traversedChild(const x3d::nodes::X3DNode &node,
    const Mat4 &world, const x3d::core::SFVec3f &eyeWorld,
    const ForcedLodLevels *levels = nullptr, const extract::PathKey &path = {});

} // namespace x3d::runtime

#endif
