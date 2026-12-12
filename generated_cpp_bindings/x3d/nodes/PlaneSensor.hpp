#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DDragSensorNode.hpp"
#include <string>
#include <utility>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFRotation;
using x3d::core::SFVec2f;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class PlaneSensor
 * @brief PlaneSensor converts pointing device motion into 2D translation
 * parallel to the local Z=0 plane.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/pointingDeviceSensor.html#PlaneSensor
 */
class PlaneSensor : public virtual X3DDragSensorNode {
public:
  PlaneSensor() noexcept;

  ~PlaneSensor();

  static SFRotation getDefaultAxisRotation();

  static SFVec2f getDefaultMaxPosition();

  static SFVec2f getDefaultMinPosition();

  static SFVec3f getDefaultOffset();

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
   * SFVec2f; access: inputOutput. Borrows the stored value.
   * @details minPosition and maxPosition clamp translations to a range of
   * values measured from origin of Z=0 plane default maxPosition < minPosition
   * means no clamping.
   */
  const SFVec2f &getMaxPosition() const { return _maxPosition; }

  /**
   * Access: inputOutput.
   * @details minPosition and maxPosition clamp translations to a range of
   * values measured from origin of Z=0 plane default maxPosition < minPosition
   * means no clamping.
   */
  void setMaxPosition(const SFVec2f &value) { _maxPosition = value; }

  void setMaxPosition(SFVec2f &&value) { _maxPosition = std::move(value); }

  /**
   * SFVec2f; access: inputOutput. Borrows the stored value.
   * @details minPosition and maxPosition clamp translations to a range of
   * values measured from origin of Z=0 plane default maxPosition < minPosition
   * means no clamping.
   */
  const SFVec2f &getMinPosition() const { return _minPosition; }

  /**
   * Access: inputOutput.
   * @details minPosition and maxPosition clamp translations to a range of
   * values measured from origin of Z=0 plane default maxPosition < minPosition
   * means no clamping.
   */
  void setMinPosition(const SFVec2f &value) { _minPosition = value; }

  void setMinPosition(SFVec2f &&value) { _minPosition = std::move(value); }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details Sends event and remembers last value sensed.
   */
  const SFVec3f &getOffset() const { return _offset; }

  /**
   * Access: inputOutput.
   * @details Sends event and remembers last value sensed.
   */
  void setOffset(const SFVec3f &value) { _offset = value; }

  void setOffset(SFVec3f &&value) { _offset = std::move(value); }

  /**
   * SFVec3f; access: outputOnly. Borrows the stored value.
   * @details translation_changed events equal sum of relative translation
   * change plus offset value.
   */
  const SFVec3f &getTranslation_changed() const { return _translation_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details translation_changed events equal sum of relative translation
   * change plus offset value.
   */
  void emitTranslation_changed(const SFVec3f &value) {
    _translation_changed = value;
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

private:
  SFRotation _axisRotation;

  SFVec2f _maxPosition;

  SFVec2f _minPosition;

  SFVec3f _offset;

  SFVec3f _translation_changed;
};

} // namespace x3d::nodes
