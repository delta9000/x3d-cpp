// TimeSensorSystem.hpp
// The canonical animation driver: a time-driven System implementing the full
// TimeSensor lifecycle on top of the shared X3DTimeDependentNode clock
// (X3DTimeDependentSystem). It reads enabled/loop/cycleInterval off the node
// and emits the TimeSensor-specific continuous outputs — fraction_changed,
// time, the cycleTime pulse and the X3D 4.1 cycleComplete/cycleCompleteTime/
// cycleCount outputs — while the base owns isActive/isPaused and the
// elapsed-time clock.
// A browser registers one TimeSensorSystem
// and `attach`es every TimeSensor; each `tick(now)` advances them all and the
// emitted outputs cascade onward (typically to an interpolator).
#ifndef X3D_RUNTIME_TIME_SENSOR_SYSTEM_HPP
#define X3D_RUNTIME_TIME_SENSOR_SYSTEM_HPP

#include "X3DExecutionContext.hpp"
#include "NodeKind.hpp"
#include "X3DTimeDependentSystem.hpp"

#include "x3d/nodes/TimeSensor.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include "CoreTypes.hpp"

namespace x3d::runtime {


/**
 * @brief Full TimeSensor lifecycle as a time-driven System.
 * @details Derives the shared clock machine from X3DTimeDependentSystem and
 *          plugs in TimeSensor's enabled/loop/cycleInterval reads plus its
 *          continuous outputs. Each active, unpaused tick emits
 *          `time = now`, `fraction_changed = frac`; each cycle boundary
 *          (including activation) emits `cycleTime = startTime +
 *          cycleIndex*cycleInterval` (the cycle-start time). The base emits
 *          `isActive`, `isPaused`, and `elapsedTime`.
 */
class TimeSensorSystem : public X3DTimeDependentSystem {
public:
  ~TimeSensorSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(x3d::nodes::X3DNode *node, X3DExecutionContext &ctx) override {
    if (hasNodeKind(node, kKindTimeSensor))
      X3DTimeDependentSystem::attach(node, ctx);
  }

  void sampleContinuous(double now, X3DExecutionContext &ctx) override {
    update(now, ctx);
  }

protected:
  bool readEnabled(x3d::nodes::X3DTimeDependentNode *node) const override {
    return sensor(node)->getEnabled();
  }
  bool readLoop(x3d::nodes::X3DTimeDependentNode *node) const override {
    return sensor(node)->getLoop();
  }
  double readCycleInterval(x3d::nodes::X3DTimeDependentNode *node) const override {
    return sensor(node)->getCycleInterval();
  }

  void emitCycleOutputs(x3d::nodes::X3DTimeDependentNode *node, double frac, double now,
                        double elapsed, X3DExecutionContext &ctx) override {
    (void)elapsed; // elapsedTime is emitted by the base.
    // X3D 4.1 §8.4.1: "if the reverse field is true, the computation of output
    // event fraction_changed is 1 - currentFraction", at a cycle's end too.
    const double sent = sensor(node)->getReverse() ? 1.0 - frac : frac;
    ctx.postTimeSensorOutputs(node, now, static_cast<SFFloat>(sent));
  }

  void emitCycleTime(x3d::nodes::X3DTimeDependentNode *node, double cycleStart,
                     X3DExecutionContext &ctx) override {
    // Spec 8.4.1: cycleTime == time at the beginning of the current cycle
    // (startTime + cycleIndex*cycleInterval), supplied by the base.
    emit<SFTime>(ctx, node, "cycleTime", static_cast<SFTime>(cycleStart));
  }

  void emitCycleComplete(x3d::nodes::X3DTimeDependentNode *node, double endTime,
                         std::int64_t completed, X3DExecutionContext &ctx) override {
    // X3D 4.1 §8.4.1: cycleCount is 0 at startTime and counts completed cycles;
    // cycleComplete and cycleCompleteTime are sent only at the end of a cycle.
    // SFInt32 saturates: a tiny cycleInterval completes more cycles than it holds.
    emit<SFInt32>(ctx, node, "cycleCount",
                  static_cast<SFInt32>(std::min<std::int64_t>(completed, INT32_MAX)));
    if (std::isnan(endTime)) return; // run start: count only
    emit<SFBool>(ctx, node, "cycleComplete", SFBool{true});
    emit<SFTime>(ctx, node, "cycleCompleteTime", static_cast<SFTime>(endTime));
  }

private:
  static x3d::nodes::TimeSensor *sensor(x3d::nodes::X3DTimeDependentNode *node) {
    return &x3d::core::nodeCast<x3d::nodes::TimeSensor>(*node);
  }
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_TIME_SENSOR_SYSTEM_HPP
