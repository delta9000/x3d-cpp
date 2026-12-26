#pragma once

#include "JointConstraint.hpp"

#include <vector>

namespace x3d::runtime::jolt {

/// Joints coupled through dynamic bodies. Jolt still owns the individual
/// island edges. The first edge solves all of them together in each iteration.
class JointGroup {
public:
  static void rebuild(std::vector<JointGroup> &groups,
                      const std::vector<JPH::Ref<JointConstraint>> &constraints);
  void updateActivity();

private:
  friend class JointConstraint;
  struct Node {
    JPH::Body *body;
    float invMass{};
    double reachSq{}; // longest arm squared for a span between fixed supports
    JPH::DVec3 axes[3]{}; // principal axes scaled by the square root of inverse inertia
    JPH::DVec3 inverseInertia(JPH::DVec3 torque) const;
    JPH::DVec3 linear{}, angular{}; // accumulated impulse from all incident joints
  };
  struct Link {
    JointConstraint *joint;
    std::size_t a, b;       // indices into nodes_, in the joint's own order
    std::size_t firstLink;  // earliest link sharing a dynamic body
    std::size_t firstRow{}; // recomputed from the current row counts
  };
  struct Equation {
    double d, invD, x;
    std::size_t first;
  };

  std::vector<Link> links_;
  std::vector<Node> nodes_;
  std::vector<Equation> equations_;
  std::vector<double> lower_; // unit lower triangle, stored by distance from diagonal
  std::size_t width_ = 0, count_ = 0;
  bool active_ = false, closed_ = false;
  bool hasSoftAnchors_ = false, fixedSpan_ = false;
  int velocityIteration_ = 0;

  void factor(bool position);
  bool solve();
  void apply(bool position);
  void setup(float deltaTime);
  void warmStart(float ratio);
  bool prepareFixedSpan();
  bool solveVelocity(float deltaTime);
  bool solvePosition(float deltaTime, float baumgarte);
};

} // namespace x3d::runtime::jolt
