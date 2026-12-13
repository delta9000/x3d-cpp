// InterpolatorRegistration.hpp
// One call wires every interpolator System into an execution context. This is
// the registry-of-behavior seam that replaces 8 separate per-type files.
// makeInterpolatorSystems() is the single source of truth for the system list
// (the 8 linear interpolators + the 5 non-linear ones: 3 spline + squad + ease);
// X3DSceneBridge's attachInterpolators() attaches them to every node.
#ifndef X3D_RUNTIME_INTERPOLATOR_REGISTRATION_HPP
#define X3D_RUNTIME_INTERPOLATOR_REGISTRATION_HPP

#include "InterpolatorSystem.hpp"
#include "GeoPositionInterpolatorSystem.hpp"
#include "NurbsInterpolatorSystem.hpp"
#include "SplineInterpolatorSystem.hpp"

#include "x3d/nodes/ColorInterpolator.hpp"
#include "x3d/nodes/CoordinateInterpolator.hpp"
#include "x3d/nodes/CoordinateInterpolator2D.hpp"
#include "x3d/nodes/EaseInEaseOut.hpp"
#include "x3d/nodes/NormalInterpolator.hpp"
#include "x3d/nodes/OrientationInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator.hpp"
#include "x3d/nodes/PositionInterpolator2D.hpp"
#include "x3d/nodes/ScalarInterpolator.hpp"
#include "x3d/nodes/SplinePositionInterpolator.hpp"
#include "x3d/nodes/SplinePositionInterpolator2D.hpp"
#include "x3d/nodes/SplineScalarInterpolator.hpp"
#include "x3d/nodes/SquadOrientationInterpolator.hpp"

#include <cfenv>
#include <cstring>
#include <memory>
#include <optional>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {
namespace xn = x3d::nodes;

/// Build the full interpolator System set (single source of truth for the list).
inline std::vector<std::shared_ptr<System>> makeInterpolatorSystems() {
  std::vector<std::shared_ptr<System>> systems;
  // Linear interpolators (§19.4.1-9).
  systems.push_back(std::make_shared<InterpolatorSystem<xn::ScalarInterpolator, float>>(
      [](const float &a, const float &b, float t) { return lerpf(a, b, t); }));
  systems.push_back(std::make_shared<InterpolatorSystem<xn::PositionInterpolator, SFVec3f>>(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return lerpVec3(a, b, t); }));
  systems.push_back(std::make_shared<GeoPositionInterpolatorSystem>());
  systems.push_back(std::make_shared<InterpolatorSystem<xn::PositionInterpolator2D, SFVec2f>>(
      [](const SFVec2f &a, const SFVec2f &b, float t) { return lerpVec2(a, b, t); }));
  systems.push_back(std::make_shared<InterpolatorSystem<xn::ColorInterpolator, SFColor>>(
      [](const SFColor &a, const SFColor &b, float t) { return lerpColorHsv(a, b, t); }));
  systems.push_back(std::make_shared<InterpolatorSystem<xn::OrientationInterpolator, SFRotation>>(
      [](const SFRotation &a, const SFRotation &b, float t) {
        // Synchronized tracks often sample the same rotation. Compare the
        // live operands bit for bit (including signed zeros), never node or
        // array addresses. Only reuse results computed in the default mode.
        struct Sample {
          SFRotation a, b;
          Quat from, to;
          float t;
          SFRotation value;
        };
        thread_local std::optional<Sample> last;
        if (std::fegetround() != FE_TONEAREST) return slerpRotation(a, b, t);
        // Tracks with different clocks can still share a key span.
        if (!last || std::memcmp(&last->a, &a, sizeof(a)) != 0 ||
            std::memcmp(&last->b, &b, sizeof(b)) != 0) {
          last = Sample{a, b, quatFromRotation(a), quatFromRotation(b), t, {}};
        } else if (std::memcmp(&last->t, &t, sizeof(t)) == 0) {
          return last->value;
        }
        last->t = t;
        last->value = rotationFromQuat(slerp(last->from, last->to, t));
        return last->value;
      }));
  systems.push_back(std::make_shared<MultiInterpolatorSystem<xn::CoordinateInterpolator, SFVec3f>>(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return lerpVec3(a, b, t); }));
  systems.push_back(std::make_shared<MultiInterpolatorSystem<xn::CoordinateInterpolator2D, SFVec2f>>(
      [](const SFVec2f &a, const SFVec2f &b, float t) { return lerpVec2(a, b, t); }));
  systems.push_back(std::make_shared<MultiInterpolatorSystem<xn::NormalInterpolator, SFVec3f>>(
      [](const SFVec3f &a, const SFVec3f &b, float t) { return slerpNormal(a, b, t); }));
  // Non-linear interpolators (§19.2.4 Hermite spline, §19.4.13 Squad) + the
  // §19.4.4 EaseInEaseOut fraction modifier.
  systems.push_back(std::make_shared<SplineInterpolatorSystem<xn::SplinePositionInterpolator, SFVec3f>>());
  systems.push_back(std::make_shared<SplineInterpolatorSystem<xn::SplinePositionInterpolator2D, SFVec2f>>());
  systems.push_back(std::make_shared<SplineInterpolatorSystem<xn::SplineScalarInterpolator, float>>());
  systems.push_back(std::make_shared<SquadOrientationInterpolatorSystem>());
  systems.push_back(std::make_shared<EaseInEaseOutSystem>());
  systems.push_back(std::make_shared<NurbsPositionInterpolatorSystem>());
  systems.push_back(std::make_shared<NurbsOrientationInterpolatorSystem>());
  systems.push_back(std::make_shared<NurbsSurfaceInterpolatorSystem>());
  return systems;
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_INTERPOLATOR_REGISTRATION_HPP
