#include "HAnimJointLimits.hpp"

#include "Mat4.hpp"
#include "x3d/nodes/HAnimJoint.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace x3d::runtime::hanim {

SFRotation limitedJointRotation(const x3d::nodes::X3DNode &node, const SFRotation &authored) {
  const auto *joint = dynamic_cast<const x3d::nodes::HAnimJoint *>(&node);
  if (!joint) return authored;
  const auto &lower = joint->getLlimit();
  const auto &upper = joint->getUlimit();
  if (lower.empty() || upper.empty()) return authored;
  auto defaultLimit = [](const MFFloat &values) {
    return values.size() == 3 && std::ranges::all_of(values, [](float v) { return v == 0; });
  };
  // The generated bindings store two zero triplets even on an unrestricted joint.
  if (defaultLimit(lower) && defaultLimit(upper)) return authored;

  auto inverse = [](const SFRotation &r) { return SFRotation{r.x, r.y, r.z, -r.angle}; };
  const auto &orientation = joint->getLimitOrientation();
  const Mat4 frame = Mat4::rotation(orientation);
  const Mat4 frameInv = Mat4::rotation(inverse(orientation));
  const auto &m = (frameInv * Mat4::rotation(authored) * frame).m;

  // Principal X/Y/Z angles for Rz * Ry * Rx. At gimbal lock choose X = 0.
  const float cosY = std::hypot(m[0], m[1]);
  std::array<float, 3> angles{
      cosY > 1e-6f ? std::atan2(m[6], m[10]) : 0.0f,
      std::atan2(-m[2], cosY),
      cosY > 1e-6f ? std::atan2(m[1], m[0]) : std::atan2(-m[4], m[5])};
  bool clamped = false;
  for (std::size_t axis = 0; axis < std::min({angles.size(), lower.size(), upper.size()}); ++axis) {
    if (!std::isfinite(lower[axis]) || !std::isfinite(upper[axis]) || lower[axis] > upper[axis])
      continue;
    const float angle = std::clamp(angles[axis], lower[axis], upper[axis]);
    clamped |= angle != angles[axis];
    angles[axis] = angle;
  }
  if (!clamped) return authored;
  const Mat4 limited = Mat4::rotation({0, 0, 1, angles[2]}) *
                       Mat4::rotation({0, 1, 0, angles[1]}) *
                       Mat4::rotation({1, 0, 0, angles[0]});
  return rotationFromMatrix(frame * limited * frameInv);
}

} // namespace x3d::runtime::hanim
