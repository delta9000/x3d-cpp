#include "HAnimJointLimits.hpp"

#include "Mat4.hpp"
#include "x3d/nodes/HAnimJoint.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace x3d::runtime::hanim {

SFRotation limitedJointRotation(const x3d::nodes::X3DNode &node, const SFRotation &authored) {
  const auto *joint = dynamic_cast<const x3d::nodes::HAnimJoint *>(&node);
  if (!joint) return authored;
  // §26.3.3 defines each empty array as its own zero triplet.
  constexpr std::array<float, 3> zeros{};
  const auto defaultIfEmpty = [&](const MFFloat &values) -> std::span<const float> {
    return values.empty() ? std::span<const float>{zeros} : std::span<const float>{values};
  };
  const auto lower = defaultIfEmpty(joint->getLlimit());
  const auto upper = defaultIfEmpty(joint->getUlimit());
  const auto defaultLimit = [](std::span<const float> values) {
    return values.size() == 3 && std::ranges::all_of(values, [](float v) { return v == 0; });
  };
  // X3D 4.x defaults both bounds to 0 0 0, which means unrestricted. The same
  // reading applies per axis below: a 0..0 pair leaves that axis free, so a
  // file that bounds only X does not lock Y and Z.
  if (defaultLimit(lower) && defaultLimit(upper)) return authored;

  auto inverse = [](const SFRotation &r) { return SFRotation{r.x, r.y, r.z, -r.angle}; };
  const auto &orientation = joint->getLimitOrientation();
  if (!std::isfinite(orientation.x) || !std::isfinite(orientation.y) ||
      !std::isfinite(orientation.z) || !std::isfinite(orientation.angle)) return authored;
  const Mat4 frame = Mat4::rotation(orientation);
  const Mat4 frameInv = Mat4::rotation(inverse(orientation));
  const auto &m = (frameInv * Mat4::rotation(authored) * frame).m;

  // Principal X/Y/Z angles for Rz * Ry * Rx. At gimbal lock choose X = 0.
  const float cosY = std::hypot(m[0], m[1]);
  std::array<float, 3> angles{
      cosY > 1e-6f ? std::atan2(m[6], m[10]) : 0.0f,
      std::atan2(-m[2], cosY),
      cosY > 1e-6f ? std::atan2(m[1], m[0]) : std::atan2(-m[4], m[5])};
  // A pure Y rotation has a continuous single-axis representation through
  // +/-pi/2. The principal branch would introduce two half turns, which a
  // Y hinge with X and Z locked would then discard.
  if (std::hypot(m[4], m[6]) <= 1e-6f && m[5] > 0)
    angles = {0.0f, std::atan2(m[8], m[0]), 0.0f};

  bool clamped = false;
  for (std::size_t axis = 0; axis < std::min({angles.size(), lower.size(), upper.size()}); ++axis) {
    if (!std::isfinite(lower[axis]) || !std::isfinite(upper[axis]) || lower[axis] > upper[axis])
      continue;
    if (lower[axis] == 0 && upper[axis] == 0) continue; // unrestricted axis
    if (angles[axis] >= lower[axis] && angles[axis] <= upper[axis]) continue;
    // Endpoint distance on the circle also handles the +/-pi branch cut.
    constexpr double turn = 2.0 * std::numbers::pi;
    const double width = static_cast<double>(upper[axis]) - lower[axis];
    double offset = std::fmod(static_cast<double>(angles[axis]) - lower[axis], turn);
    if (offset < 0) offset += turn;
    if (offset <= width) continue; // the same orientation lies inside the bounds
    angles[axis] = offset - width < turn - offset ? upper[axis] : lower[axis];
    clamped = true;
  }
  if (!clamped) return authored;
  const Mat4 limited = Mat4::rotation({0, 0, 1, angles[2]}) *
                       Mat4::rotation({0, 1, 0, angles[1]}) *
                       Mat4::rotation({1, 0, 0, angles[0]});
  return rotationFromMatrix(frame * limited * frameInv);
}

} // namespace x3d::runtime::hanim
