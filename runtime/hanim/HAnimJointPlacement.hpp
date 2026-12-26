#ifndef X3D_RUNTIME_HANIM_JOINT_PLACEMENT_HPP
#define X3D_RUNTIME_HANIM_JOINT_PLACEMENT_HPP

#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNormalNode.hpp"

#include <algorithm>
#include <array>
#include <string_view>

namespace x3d::runtime::hanim {

inline constexpr std::string_view jointPlacementDiagnostic =
    "HAnimJoint must be a child of HAnimJoint or in HAnimHumanoid.skeleton";

// §26.3.3 regulates placement edges. These built-in reference fields can
// name a joint placed elsewhere in the scene.
inline bool allowsJointInField(const nodes::X3DNode &parent, std::string_view field) {
  if (field == "targetObject" || field == "pickTarget") return true;
  const auto type = parent.nodeTypeName();
  return (type == "HAnimJoint" && (field == "children" || field == "addChildren")) ||
         (type == "HAnimHumanoid" && (field == "skeleton" || field == "joints")) ||
         (type == "HAnimPose" && field == "children") || // X3D 4.1
         (type == "GeoMetadata" && field == "data");
}

// §26.3.2. The skin grammar's IndexedFanSet is IndexedTriangleFanSet (§11.4.7).
inline bool validHumanoidReference(std::string_view field, const nodes::X3DNode &child) {
  if (field == "joints") return child.nodeTypeName() == "HAnimJoint";
  if (field == "segments") return child.nodeTypeName() == "HAnimSegment";
  if (field == "sites" || field == "viewpoints") return child.nodeTypeName() == "HAnimSite";
  if (field == "motions") return child.nodeTypeName() == "HAnimMotion";
  if (field == "skeleton") {
    const auto type = child.nodeTypeName();
    return type == "HAnimJoint" || type == "HAnimSite";
  }
  if (field == "skinCoord" || field == "skinBindingCoords") {
    const auto type = child.nodeTypeName();
    return type == "Coordinate" || type == "CoordinateDouble";
  }
  if (field == "skinNormal" || field == "skinBindingNormals")
    return dynamic_cast<const nodes::X3DNormalNode *>(&child) != nullptr;
  if (field == "skin") {
    constexpr std::array<std::string_view, 11> types{
        "Group", "LOD", "Shape", "Switch", "Transform", "IndexedFaceSet", "IndexedTriangleFanSet",
        "IndexedLineSet", "IndexedQuadSet", "IndexedTriangleSet", "IndexedTriangleStripSet"};
    return std::ranges::find(types, child.nodeTypeName()) != types.end();
  }
  return true;
}

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_JOINT_PLACEMENT_HPP
