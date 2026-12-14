#include "HAnimIK.hpp"

#include "HAnimJointLimits.hpp"
#include "TransformSystem.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/HAnimJoint.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime::hanim {

using x3d::core::SFRotation;
using x3d::core::SFVec3f;

namespace {

bool finite(const SFVec3f &v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

// HAnimJoint local matrix T * C * R * SR * S * -SR * -C, split around R.
struct JointFrame {
  const x3d::nodes::HAnimJoint *joint = nullptr;
  Mat4 before = Mat4::identity(); // T * C
  Mat4 after = Mat4::identity();  // SR * S * -SR * -C
  SFVec3f center{0, 0, 0};
  SFRotation rotation{0, 0, 1, 0};
};

JointFrame frameOf(const x3d::nodes::X3DNode *node) {
  JointFrame f;
  f.joint = dynamic_cast<const x3d::nodes::HAnimJoint *>(node);
  if (!f.joint) return f;
  const SFVec3f t = f.joint->getTranslation();
  f.center = f.joint->getCenter();
  const SFRotation sr = f.joint->getScaleOrientation();
  const SFRotation srInv{sr.x, sr.y, sr.z, -sr.angle};
  f.before = Mat4::translation(vec3::add(t, f.center));
  f.after = Mat4::rotation(sr) * Mat4::scale(f.joint->getScale()) * Mat4::rotation(srInv) *
            Mat4::translation(vec3::scale(f.center, -1.0f));
  f.rotation = limitedJointRotation(*f.joint, f.joint->getRotation());
  return f;
}

// Scale a rotation's components about the limitOrientation axes by
// (1 - stiffness).
SFRotation stiffened(const x3d::nodes::HAnimJoint &joint, const Mat4 &delta) {
  const auto &stiffness = joint.getStiffness();
  const SFRotation lo = joint.getLimitOrientation();
  const SFRotation loInv{lo.x, lo.y, lo.z, -lo.angle};
  const SFRotation inFrame =
      rotationFromMatrix(Mat4::rotation(loInv) * delta * Mat4::rotation(lo));
  SFVec3f axis = vec3::normalizeOrZero({inFrame.x, inFrame.y, inFrame.z});
  SFVec3f v = vec3::scale(axis, inFrame.angle);
  float *c[3] = {&v.x, &v.y, &v.z};
  for (std::size_t i = 0; i < 3; ++i) {
    float s = i < stiffness.size() && std::isfinite(stiffness[i]) ? stiffness[i] : 0.0f;
    *c[i] *= 1.0f - std::clamp(s, 0.0f, 1.0f);
  }
  const float angle = vec3::length(v);
  if (angle <= 0.0f) return {0, 0, 1, 0};
  const SFRotation weighted{v.x / angle, v.y / angle, v.z / angle, angle};
  return rotationFromMatrix(Mat4::rotation(lo) * Mat4::rotation(weighted) * Mat4::rotation(loInv));
}

} // namespace

std::vector<IkJointRotation> solveJointChainIK(const std::vector<const x3d::nodes::X3DNode *> &chain,
                                               const SFVec3f &effector, const Mat4 &parentWorld,
                                               const SFVec3f &target, IkOptions options) {
  std::vector<JointFrame> frames;
  frames.reserve(chain.size());
  for (const auto *node : chain) frames.push_back(frameOf(node));
  std::vector<IkJointRotation> out;
  out.reserve(frames.size());
  const auto result = [&] {
    for (std::size_t i = 0; i < frames.size(); ++i)
      out.push_back({chain[i], frames[i].rotation});
    return out;
  };
  if (frames.empty() || !finite(effector) || !finite(target)) return result();

  std::vector<Mat4> world(frames.size());
  const auto recompute = [&](std::size_t from) {
    for (std::size_t k = from; k < frames.size(); ++k) {
      const Mat4 &above = k == 0 ? parentWorld : world[k - 1];
      world[k] = frames[k].joint ? above * frames[k].before * Mat4::rotation(frames[k].rotation) *
                                       frames[k].after
                                 : above;
    }
  };
  recompute(0);
  const int sweeps = std::clamp(options.iterations, 0, 256);
  const float tolerance = std::isfinite(options.tolerance) ? std::max(options.tolerance, 0.0f) : 0.0f;
  for (int sweep = 0; sweep < sweeps; ++sweep) {
    if (vec3::length(vec3::sub(world.back().transformPoint(effector), target)) <= tolerance) break;
    for (std::size_t j = frames.size(); j-- > 0;) {
      JointFrame &f = frames[j];
      if (!f.joint) continue;
      const Mat4 &above = j == 0 ? parentWorld : world[j - 1];
      // The rotation acts in the parent frame moved to the joint's center.
      const Mat4 pivotFrame = above * f.before;
      const Mat4 toPivot = pivotFrame.inverse();
      const SFVec3f eff = toPivot.transformPoint(world.back().transformPoint(effector));
      const SFVec3f goal = toPivot.transformPoint(target);
      const SFVec3f a = vec3::normalizeOrZero(eff), b = vec3::normalizeOrZero(goal);
      const SFVec3f axis = vec3::cross(a, b);
      const float sinA = vec3::length(axis), cosA = vec3::dot(a, b);
      if (sinA <= 1e-7f) continue;
      const SFRotation step{axis.x / sinA, axis.y / sinA, axis.z / sinA, std::atan2(sinA, cosA)};
      const SFRotation weighted = stiffened(*f.joint, Mat4::rotation(step));
      f.rotation = limitedJointRotation(
          *f.joint, rotationFromMatrix(Mat4::rotation(weighted) * Mat4::rotation(f.rotation)));
      recompute(j);
    }
  }
  return result();
}

std::vector<IkJointRotation> solveJointChainIK(const X3DExecutionContext &ctx,
                                               const std::vector<const x3d::nodes::X3DNode *> &chain,
                                               const SFVec3f &effector, const SFVec3f &target,
                                               IkOptions options) {
  Mat4 parentWorld = Mat4::identity();
  if (!chain.empty() && chain.front())
    parentWorld = ctx.worldTransformAny(chain.front()) *
                  TransformSystem::localMatrix(chain.front(), ctx.geoProjection()).inverse();
  return solveJointChainIK(chain, effector, parentWorld, target, options);
}

} // namespace x3d::runtime::hanim
