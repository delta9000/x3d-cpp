#include "FollowerSystem.hpp"

#include "x3d/nodes/ColorChaser.hpp"
#include "x3d/nodes/ColorDamper.hpp"
#include "x3d/nodes/CoordinateChaser.hpp"
#include "x3d/nodes/CoordinateDamper.hpp"
#include "x3d/nodes/OrientationChaser.hpp"
#include "x3d/nodes/OrientationDamper.hpp"
#include "x3d/nodes/PositionChaser.hpp"
#include "x3d/nodes/PositionChaser2D.hpp"
#include "x3d/nodes/PositionDamper.hpp"
#include "x3d/nodes/PositionDamper2D.hpp"
#include "x3d/nodes/ScalarChaser.hpp"
#include "x3d/nodes/ScalarDamper.hpp"
#include "x3d/nodes/TexCoordChaser2D.hpp"
#include "x3d/nodes/TexCoordDamper2D.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace x3d::runtime {

float detail::damperCoefficient(double dt, double tau) {
  return static_cast<float>(std::exp(-dt / tau));
}

float detail::chaserResponse(double now, double start, double duration) {
  const float x = duration <= 0.0 ? 1.0f : static_cast<float>(std::clamp((now - start) / duration, 0.0, 1.0));
  return (1.0f - std::cos(std::numbers::pi_v<float> * x)) * 0.5f;
}

template class DamperSystem<x3d::nodes::ScalarDamper, float>;
template class ChaserSystem<x3d::nodes::ScalarChaser, float>;
template class DamperSystem<x3d::nodes::PositionDamper, SFVec3f>;
template class ChaserSystem<x3d::nodes::PositionChaser, SFVec3f>;
template class DamperSystem<x3d::nodes::PositionDamper2D, SFVec2f>;
template class ChaserSystem<x3d::nodes::PositionChaser2D, SFVec2f>;
template class DamperSystem<x3d::nodes::ColorDamper, SFColor>;
template class ChaserSystem<x3d::nodes::ColorChaser, SFColor>;
template class DamperSystem<x3d::nodes::OrientationDamper, SFRotation>;
template class ChaserSystem<x3d::nodes::OrientationChaser, SFRotation>;
template class DamperSystem<x3d::nodes::CoordinateDamper, MFVec3f>;
template class ChaserSystem<x3d::nodes::CoordinateChaser, MFVec3f>;
template class DamperSystem<x3d::nodes::TexCoordDamper2D, MFVec2f>;
template class ChaserSystem<x3d::nodes::TexCoordChaser2D, MFVec2f>;

} // namespace x3d::runtime
