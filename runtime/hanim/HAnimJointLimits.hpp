#ifndef X3D_RUNTIME_HANIM_JOINT_LIMITS_HPP
#define X3D_RUNTIME_HANIM_JOINT_LIMITS_HPP

#include "x3d/core/X3Dtypes.hpp"

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime::hanim {

/// The rotation applied to an HAnimJoint's live transform.
x3d::core::SFRotation limitedJointRotation(const x3d::nodes::X3DNode &node,
                                           const x3d::core::SFRotation &authored);

} // namespace x3d::runtime::hanim

#endif
