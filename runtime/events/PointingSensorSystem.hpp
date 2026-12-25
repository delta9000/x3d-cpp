#ifndef X3D_RUNTIME_POINTING_SENSOR_SYSTEM_HPP
#define X3D_RUNTIME_POINTING_SENSOR_SYSTEM_HPP

#include "X3DSystem.hpp"

#include <vector>

namespace x3d::runtime {

struct PickResult;
struct Ray;

/**
 * @brief Drives pointing-device sensors (TouchSensor + drag sensors) from the
 *        input seam.
 * @details Registered as a System on X3DExecutionContext; its `update(now,ctx)`
 *          runs each tick before the cascade drains. Resolution follows the
 *          spec: nearest geometry (§20.2.3, via pickClosest) → lowest enabled
 *          pointing-device sensor on the hit's path (§20.2.1). A grab (active
 *          sensor) takes exclusive ownership of motion until button-up. The
 *          grabbed sensor's type selects the per-motion behavior.
 */
class PointingSensorSystem : public System {
public:
  PointingSensorSystem();
  ~PointingSensorSystem() override;

  // All enabled sensors tied lowest in the hit hierarchy (§20.2.1).
  // Returns borrowed nodes without changing input state.
  static std::vector<X3DNode *> resolve(const X3DExecutionContext &ctx,
                                        const PickResult &pick);
  // The Anchor tied with those sensors: the group they are in, so a press
  // activates it as well. Null when it is another group.
  static X3DNode *tiedAnchor(const X3DExecutionContext &ctx, const PickResult &pick);

  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void beforeDetach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &ctx) override;
  void update(double now, X3DExecutionContext &ctx) override;

private:
  struct ActiveSensor;

  void beginDrag(X3DExecutionContext &ctx, ActiveSensor &a, const PickResult &pick,
                 const Ray &activationRay);
  void emitDragMotion(X3DExecutionContext &ctx, ActiveSensor &a, const Ray &ray);
  void emitDragDeactivate(X3DExecutionContext &ctx, const ActiveSensor &a);

  // cross-tick state
  unsigned long lastRevision_ = static_cast<unsigned long>(-1); // force 1st run
  unsigned long lastMotion_ = 0;        // PointerState::motion at the last update
  std::vector<X3DNode *> over_;         // tied sensors currently isOver==`TRUE`
  std::vector<ActiveSensor> active_;    // independently grabbed tied sensors
  bool buttonWasDown_ = false;          // for button-down edge detection
  bool inventoried_ = false;            // did attach() scan the scene?
  int sensorCount_ = 0;                 // pointing-device sensors found by attach()
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_POINTING_SENSOR_SYSTEM_HPP
