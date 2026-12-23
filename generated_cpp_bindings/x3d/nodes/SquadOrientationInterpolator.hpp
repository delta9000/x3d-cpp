#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DInterpolatorNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFRotation;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFRotation;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class SquadOrientationInterpolator
 * @brief SquadOrientationInterpolator performs non-linear interpolation among
 * paired lists of rotation values to produce an SFRotation value_changed output
 * event.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/interpolators.html#SquadOrientationInterpolator
 */
class SquadOrientationInterpolator : public virtual X3DInterpolatorNode {
public:
  SquadOrientationInterpolator() noexcept;

  ~SquadOrientationInterpolator();

  static SFBool getDefaultNormalizeVelocity();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Interpolation"; }

  static int componentLevel() { return 5; }

  /**
   * MFRotation; access: inputOutput. Borrows the stored value.
   * @details Output values for nonlinear interpolation, each corresponding to
   * an input-fraction value in the key array.
   */
  const MFRotation &getKeyValue() const { return _keyValue.get(); }

  /**
   * Access: inputOutput.
   * @details Output values for nonlinear interpolation, each corresponding to
   * an input-fraction value in the key array.
   */
  void setKeyValue(const MFRotation &value);

  void setKeyValue(MFRotation &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareKeyValue(const SquadOrientationInterpolator &source) {
    _keyValue = source._keyValue;
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details normalizeVelocity field specifies whether the velocity vectors are
   * normalized to produce smooth speed transitions, or transformed into
   * tangency vectors.
   */
  const SFBool &getNormalizeVelocity() const { return _normalizeVelocity; }

  /**
   * Access: inputOutput.
   * @details normalizeVelocity field specifies whether the velocity vectors are
   * normalized to produce smooth speed transitions, or transformed into
   * tangency vectors.
   */
  void setNormalizeVelocity(const SFBool &value) { _normalizeVelocity = value; }

  /**
   * SFRotation; access: outputOnly. Borrows the stored value.
   * @details Nonlinearly interpolated output value computed by using current
   * time fraction along with corresponding key, keyValue and keyVelocity
   * values.
   */
  const SFRotation &getValue_changed() const { return _value_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Nonlinearly interpolated output value computed by using current
   * time fraction along with corresponding key, keyValue and keyVelocity
   * values.
   */
  void emitValue_changed(const SFRotation &value) { _value_changed = value; }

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
  SharedField<MFRotation> _keyValue;

  SFBool _normalizeVelocity;

  SFRotation _value_changed;
};

} // namespace x3d::nodes
