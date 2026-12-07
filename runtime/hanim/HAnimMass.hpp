#ifndef X3D_RUNTIME_HANIM_MASS_HPP
#define X3D_RUNTIME_HANIM_MASS_HPP

#include "Mat4.hpp"
#include "x3d/core/X3Dtypes.hpp"

#include <array>
#include <vector>

namespace x3d::nodes { class X3DNode; }
namespace x3d::runtime { class X3DExecutionContext; }

namespace x3d::runtime::hanim {

/// One HAnimSegment and the world frame of its coordinate system.
struct SegmentPlacement {
  const x3d::nodes::X3DNode *segment = nullptr;
  Mat4 world = Mat4::identity();
};

/// Combined §26.3.4 mass properties of a set of segments, in world space.
struct MassProperties {
  float mass = 0.0f;                         ///< Sum of the segments' positive masses.
  x3d::core::SFVec3f centerOfMass{0, 0, 0};  ///< Mass-weighted centre; origin when mass is 0.
  /// Inertia tensor about centerOfMass, row-major 3x3, in world axes: each
  /// segment's momentsOfInertia rotated into world axes, plus m(|d|²I − d dᵀ).
  std::array<float, 9> inertia{};
  int segments = 0;                          ///< Segments that contributed mass.
};

/// Combine segment mass, centerOfMass and momentsOfInertia. A segment with a
/// non-positive or non-finite mass is skipped; momentsOfInertia other than
/// nine finite values counts as zero. Scale in `world` moves the centre but
/// does not scale the tensor.
MassProperties massProperties(const std::vector<SegmentPlacement> &segments);

/// massProperties over an HAnimHumanoid's `segments` list, each placed by
/// ctx.worldTransformAny (the first path, as the transform system uses).
MassProperties humanoidMassProperties(const X3DExecutionContext &ctx,
                                      const x3d::nodes::X3DNode &humanoid);

} // namespace x3d::runtime::hanim

#endif
