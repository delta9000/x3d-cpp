#ifndef X3D_RUNTIME_HANIM_JOINT_PLACEMENT_HPP
#define X3D_RUNTIME_HANIM_JOINT_PLACEMENT_HPP

#include "x3d/nodes/X3DNode.hpp"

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
         (type == "GeoMetadata" && field == "data");
}

// §26.3.2. These are the six skeleton/animation MFNode fields.
inline bool validHumanoidReference(std::string_view field, const nodes::X3DNode &child) {
  if (field == "joints") return child.nodeTypeName() == "HAnimJoint";
  if (field == "segments") return child.nodeTypeName() == "HAnimSegment";
  if (field == "sites" || field == "viewpoints") return child.nodeTypeName() == "HAnimSite";
  if (field == "motions") return child.nodeTypeName() == "HAnimMotion";
  if (field == "skeleton") {
    const auto type = child.nodeTypeName();
    return type == "HAnimJoint" || type == "HAnimSite";
  }
  return true;
}

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_JOINT_PLACEMENT_HPP
