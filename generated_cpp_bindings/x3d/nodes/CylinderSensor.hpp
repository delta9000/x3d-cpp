#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DDragSensorNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::SFRotation;
using x3d::core::X3DVersion;

/**
 * @class CylinderSensor
 * @brief CylinderSensor converts pointer motion (for example, a mouse or wand)
 * into rotation values using an invisible cylinder aligned with local Y-axis.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/pointingDeviceSensor.html#CylinderSensor
 */
class CylinderSensor : public virtual X3DDragSensorNode {
public:
  CylinderSensor() noexcept;

  ~CylinderSensor();

  static SFRotation getDefaultAxisRotation();

  static SFFloat getDefaultDiskAngle();

  static SFFloat getDefaultMaxAngle();

  static SFFloat getDefaultMinAngle();

  static SFFloat getDefaultOffset();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "PointingDeviceSensor"; }

  static int componentLevel() { return 1; }

  /**
   * SFRotation; access: inputOutput. Borrows the stored value.
   * @details axisRotation determines local sensor coordinate system by rotating
   * the local coordinate system.
   */
  const SFRotation &getAxisRotation() const { return _axisRotation; }

  /**
   * Access: inputOutput.
   * @details axisRotation determines local sensor coordinate system by rotating
   * the local coordinate system.
   */
  void setAxisRotation(const SFRotation &value) { _axisRotation = value; }

  void setAxisRotation(SFRotation &&value) { _axisRotation = std::move(value); }

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Help decide rotation behavior from initial relative bearing of
   * pointer drag: acute angle whether cylinder sides or end-cap disks of
   * virtual-geometry sensor are used for manipulation.
   */
  const SFFloat &getDiskAngle() const { return _diskAngle; }

  /**
   * Access: inputOutput.
   * @details Help decide rotation behavior from initial relative bearing of
   * pointer drag: acute angle whether cylinder sides or end-cap disks of
   * virtual-geometry sensor are used for manipulation.
   */
  void setDiskAngle(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setDiskAngle() for range validation.
   */

  void setDiskAngleUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details clamps rotation_changed events within range of min/max values
   * Hint: if minAngle > maxAngle, rotation is not clamped.
   */
  const SFFloat &getMaxAngle() const { return _maxAngle; }

  /**
   * Access: inputOutput.
   * @details clamps rotation_changed events within range of min/max values
   * Hint: if minAngle > maxAngle, rotation is not clamped.
   */
  void setMaxAngle(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMaxAngle() for range validation.
   */

  void setMaxAngleUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details clamps rotation_changed events within range of min/max values
   * Hint: if minAngle > maxAngle, rotation is not clamped.
   */
  const SFFloat &getMinAngle() const { return _minAngle; }

  /**
   * Access: inputOutput.
   * @details clamps rotation_changed events within range of min/max values
   * Hint: if minAngle > maxAngle, rotation is not clamped.
   */
  void setMinAngle(const SFFloat &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setMinAngle() for range validation.
   */

  void setMinAngleUnchecked(const SFFloat &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details Sends event and remembers last value sensed.
   */
  const SFFloat &getOffset() const { return _offset; }

  /**
   * Access: inputOutput.
   * @details Sends event and remembers last value sensed.
   */
  void setOffset(const SFFloat &value) { _offset = value; }

  /**
   * SFRotation; access: outputOnly. Borrows the stored value.
   * @details rotation_changed events equal sum of relative bearing changes plus
   * offset value about Y-axis in local coordinate system.
   */
  const SFRotation &getRotation_changed() const { return _rotation_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details rotation_changed events equal sum of relative bearing changes plus
   * offset value about Y-axis in local coordinate system.
   */
  void emitRotation_changed(const SFRotation &value) {
    _rotation_changed = value;
  }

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
  static void checkRangesDiskAngle(const SFFloat &value,
                                   const std::string &nodeType,
                                   const std::string &defName,
                                   std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMaxAngle(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesMinAngle(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

private:
  static void validateDiskAngle(const SFFloat &value);

  static void validateMaxAngle(const SFFloat &value);

  static void validateMinAngle(const SFFloat &value);

  SFRotation _axisRotation;

  SFFloat _diskAngle;

  SFFloat _maxAngle;

  SFFloat _minAngle;

  SFFloat _offset;

  SFRotation _rotation_changed;
};

} // namespace x3d::nodes
