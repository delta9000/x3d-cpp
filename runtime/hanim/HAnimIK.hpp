#ifndef X3D_RUNTIME_HANIM_IK_HPP
#define X3D_RUNTIME_HANIM_IK_HPP

#include "Mat4.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <vector>

namespace x3d::nodes { class X3DNode; }
namespace x3d::runtime { class X3DExecutionContext; }

namespace x3d::runtime::hanim {

/// One joint's solved rotation, for the host to write to its `rotation`.
struct IkJointRotation {
  const x3d::nodes::X3DNode *joint = nullptr;
  x3d::core::SFRotation rotation{0, 0, 1, 0};
};

struct IkOptions {
  int iterations = 16;     ///< CCD sweeps over the chain, at most 256.
  float tolerance = 1e-4f; ///< Stop once the effector is this close to the target.
};

/// Cyclic coordinate descent inverse kinematics over an HAnimJoint chain.
///
/// `chain` lists HAnimJoints from the root of the chain to its tip, each the
/// parent of the next. `effector` is a point in the tip joint's coordinate
/// system (for example an HAnimSite's translation), `parentWorld` the world
/// frame above the first joint, and `target` the world point to reach.
///
/// Each step turns one joint about its center. §26.3.3 stiffness weights the
/// step about each axis of the joint's limitOrientation frame by
/// (1 - stiffness): 0 turns freely, 1 not at all. llimit/ulimit then clamp the
/// result (limitedJointRotation). The joints are not modified: the host writes
/// the returned rotations, root first. A chain entry that is not an
/// HAnimJoint is left as it is.
std::vector<IkJointRotation> solveJointChainIK(const std::vector<const x3d::nodes::X3DNode *> &chain,
                                               const x3d::core::SFVec3f &effector,
                                               const Mat4 &parentWorld,
                                               const x3d::core::SFVec3f &target,
                                               IkOptions options = {});

/// The same over joints in a running scene: the frame above the first joint
/// is its first-path world transform without its own local transform.
std::vector<IkJointRotation> solveJointChainIK(const X3DExecutionContext &ctx,
                                               const std::vector<const x3d::nodes::X3DNode *> &chain,
                                               const x3d::core::SFVec3f &effector,
                                               const x3d::core::SFVec3f &target,
                                               IkOptions options = {});

} // namespace x3d::runtime::hanim

#endif
