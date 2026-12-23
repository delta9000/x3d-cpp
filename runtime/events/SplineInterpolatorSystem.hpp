// SplineInterpolatorSystem.hpp
// Event-driven Systems for the non-linear interpolator family:
//   - SplineInterpolatorSystem<NodeT, ValueT>: the §19.2.4 Hermite spline,
//     shared by SplinePositionInterpolator (SFVec3f), SplinePositionInterpolator2D
//     (SFVec2f), and SplineScalarInterpolator (float). Reads the node's closed /
//     keyVelocity / normalizeVelocity fields directly.
//   - SquadOrientationInterpolatorSystem: §19.4.13 Squad on rotations.
//   - EaseInEaseOutSystem: §19.4.4 fraction modifier (emits modifiedFraction_changed).
// Each wires the node's inputOnly handler in attach(), mirroring InterpolatorSystem.
// Empty-key emits no event for the interpolator nodes (§19.3.1).
#ifndef X3D_RUNTIME_SPLINE_INTERPOLATOR_SYSTEM_HPP
#define X3D_RUNTIME_SPLINE_INTERPOLATOR_SYSTEM_HPP

#include "SplineInterpolation.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/EaseInEaseOut.hpp"
#include "x3d/nodes/SquadOrientationInterpolator.hpp"

#include <any>

namespace x3d::runtime {

/// Hermite spline interpolator (keyValue is std::vector<ValueT>, output ValueT).
template <typename NodeT, typename ValueT>
class SplineInterpolatorSystem : public System {
public:
  ~SplineInterpolatorSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto *interp = dynamic_cast<NodeT *>(node);
    if (!interp) return;
    // §19.3.1: first keyValue is readable before set_fraction, without an event.
    if (!interp->getKeyValue().empty())
      interp->emitValue_changed(interp->getKeyValue().front());
    interp->setOnSet_fractionHandler(ctx.guardCallback(*this, [&ctx, interp](const SFFloat &fraction) {
      if (interp->getKey().empty() || interp->getKeyValue().empty()) return; // §19.3.1
      ctx.postOutputEvent(interp, "value_changed",
                    std::any(hermiteSpline<ValueT>(
                        interp->getKey(), interp->getKeyValue(),
                        interp->getKeyVelocity(), interp->getClosed(),
                        interp->getNormalizeVelocity(), fraction)));
    }));
  }
  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (auto *n = dynamic_cast<NodeT *>(node)) n->setOnSet_fractionHandler({});
  }
};

/// §19.4.13 Squad orientation interpolator.
class SquadOrientationInterpolatorSystem : public System {
public:
  ~SquadOrientationInterpolatorSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto *interp = dynamic_cast<x3d::nodes::SquadOrientationInterpolator *>(node);
    if (!interp) return;
    if (!interp->getKeyValue().empty())
      interp->emitValue_changed(interp->getKeyValue().front());
    interp->setOnSet_fractionHandler(ctx.guardCallback(*this, [&ctx, interp](const SFFloat &fraction) {
      if (interp->getKey().empty() || interp->getKeyValue().empty()) return; // §19.3.1
      ctx.postOutputEvent(
          interp, "value_changed",
          std::any(squadOrientation(interp->getKey(), interp->getKeyValue(),
                                    fraction, interp->getNormalizeVelocity())));
    }));
  }
  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (auto *n = dynamic_cast<x3d::nodes::SquadOrientationInterpolator *>(node))
      n->setOnSet_fractionHandler({});
  }
};

/// §19.4.4 EaseInEaseOut fraction modifier.
class EaseInEaseOutSystem : public System {
public:
  ~EaseInEaseOutSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    auto *ease = dynamic_cast<x3d::nodes::EaseInEaseOut *>(node);
    if (!ease) return;
    ease->setOnSet_fractionHandler(ctx.guardCallback(*this, [&ctx, ease](const SFFloat &fraction) {
      ctx.postOutputEvent(ease, "modifiedFraction_changed",
                    std::any(SFFloat{easeInEaseOut(
                        ease->getKey(), ease->getEaseInEaseOut(), fraction)}));
    }));
  }
  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (auto *n = dynamic_cast<x3d::nodes::EaseInEaseOut *>(node))
      n->setOnSet_fractionHandler({});
  }
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SPLINE_INTERPOLATOR_SYSTEM_HPP
