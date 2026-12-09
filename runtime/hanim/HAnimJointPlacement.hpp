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

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_JOINT_PLACEMENT_HPP
