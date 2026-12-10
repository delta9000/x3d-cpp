#pragma once

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <any>
#include <functional>
#include <stdexcept>

#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DChildNode.hpp"

#include "x3d/nodes/X3DTimeDependentNode.hpp"

#include "x3d/nodes/X3DSensorNode.hpp"

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::SFTime;
using x3d::core::X3DVersion;

/**
 * @class TimeSensor
 * @brief TimeSensor continuously generates events as time passes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/time.html#TimeSensor
 */
class TimeSensor : public virtual X3DTimeDependentNode,
                   public virtual X3DSensorNode {
public:
  TimeSensor() = default;

  ~TimeSensor() = default;

  static SFTime getDefaultCycleInterval() { return 1.0; }

  static SFBool getDefaultLoop() { return false; }

  static std::string getContainerFieldType() { return "xs:NMTOKEN"; }

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Time"; }

  static int componentLevel() { return 1; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details The cycleComplete event is only generated at the end of every
   * cycle.
   */
  const SFBool &getCycleComplete() const { return _cycleComplete; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details The cycleComplete event is only generated at the end of every
   * cycle.
   */
  void emitCycleComplete(const SFBool &value) { _cycleComplete = value; }

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details A cycleCompleteTime outputOnly event is only generated at the end
   * of every cycle.
   */
  const SFTime &getCycleCompleteTime() const { return _cycleCompleteTime; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details A cycleCompleteTime outputOnly event is only generated at the end
   * of every cycle.
   */
  void emitCycleCompleteTime(const SFTime &value) {
    _cycleCompleteTime = value;
  }

  /**
   * SFInt32; access: outputOnly. Borrows the stored value.
   * @details A cycleCount outputOnly event reports the number of completed
   * cycles in the current period of operation, and is only generated at the end
   * of every cycle.
   */
  const SFInt32 &getCycleCount() const { return _cycleCount; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details A cycleCount outputOnly event reports the number of completed
   * cycles in the current period of operation, and is only generated at the end
   * of every cycle.
   */
  void emitCycleCount(const SFInt32 &value) { _cycleCount = value; }

  /**
   * SFTime; access: inputOutput. Borrows the stored value.
   * @details cycleInterval is loop duration in seconds.
   */
  const SFTime &getCycleInterval() const { return _cycleInterval; }

  /**
   * Access: inputOutput.
   * @details cycleInterval is loop duration in seconds.
   */
  void setCycleInterval(const SFTime &value) {

    validateCycleInterval(value);

    _cycleInterval = value;
  }

  void setCycleInterval(SFTime &&value) {

    validateCycleInterval(value);

    _cycleInterval = std::move(value);
  }

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setCycleInterval() for range validation.
   */
  void setCycleIntervalUnchecked(const SFTime &value) {
    _cycleInterval = value;
  }

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details cycleTime sends a time outputOnly at startTime, and also at the
   * beginning of each new cycle (useful for synchronization with other
   * time-based objects).
   */
  const SFTime &getCycleTime() const { return _cycleTime; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details cycleTime sends a time outputOnly at startTime, and also at the
   * beginning of each new cycle (useful for synchronization with other
   * time-based objects).
   */
  void emitCycleTime(const SFTime &value) { _cycleTime = value; }

  /**
   * SFFloat; access: outputOnly. Borrows the stored value.
   * @details fraction_changed continuously sends value in range [0,1] showing
   * time progress in the current cycle.
   */
  const SFFloat &getFraction_changed() const { return _fraction_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details fraction_changed continuously sends value in range [0,1] showing
   * time progress in the current cycle.
   */
  void emitFraction_changed(const SFFloat &value) { _fraction_changed = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Repeat indefinitely when loop=true, repeat only once when
   * loop=false.
   */
  const SFBool &getLoop() const { return _loop; }

  /**
   * Access: inputOutput.
   * @details Repeat indefinitely when loop=true, repeat only once when
   * loop=false.
   */
  void setLoop(const SFBool &value) { _loop = value; }

  /**
   * SFTime; access: outputOnly. Borrows the stored value.
   * @details Time continuously sends the absolute time (value 0.
   */
  const SFTime &getTime() const { return _time; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Time continuously sends the absolute time (value 0.
   */
  void emitTime(const SFTime &value) { _time = value; }

  std::string nodeTypeName() const override;

  /**
   * Parent field used when an X3D-XML element omits containerField.
   */
  std::string defaultContainerField() const override;

  /**
   * Earliest X3D version that defines this node type (ADR-0077).
   */
  X3DVersion introducedIn() const override;

  /**
   * Own and inherited fields; the table lives for the lifetime of the program.
   */
  const FieldTable &fields() const override;

  void accept(NodeVisitor &visitor) const override;

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesCycleInterval(const SFTime &value,
                                       const std::string &nodeType,
                                       const std::string &defName,
                                       std::vector<RangeDiagnostic> &out);

private:
  static void validateCycleInterval(const SFTime &value) {

    if (value < 0)
      throw std::out_of_range("cycleInterval below minimum of 0");
  }

  SFBool _cycleComplete{};

  SFTime _cycleCompleteTime{-1.0};

  SFInt32 _cycleCount{};

  SFTime _cycleInterval{1.0};

  SFTime _cycleTime{-1.0};

  SFFloat _fraction_changed{};

  SFBool _loop{false};

  SFTime _time{-1.0};
};

} // namespace x3d::nodes
