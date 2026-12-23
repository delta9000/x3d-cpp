#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DInterpolatorNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFVec2f;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFVec2f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class SplinePositionInterpolator2D
 * @brief SplinePositionInterpolator2D performs non-linear interpolation among
 * paired lists of 2-tuple values and velocities to produce an SFVec2f
 * value_changed output event.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/interpolators.html#SplinePositionInterpolator2D
 */
class SplinePositionInterpolator2D : public virtual X3DInterpolatorNode {
public:
  SplinePositionInterpolator2D() noexcept;

  ~SplinePositionInterpolator2D();

  static SFBool getDefaultClosed();

  static SFBool getDefaultNormalizeVelocity();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Interpolation"; }

  static int componentLevel() { return 4; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether or not the curve is closed (i.
   */
  const SFBool &getClosed() const { return _closed; }

  /**
   * Access: inputOutput.
   * @details Whether or not the curve is closed (i.
   */
  void setClosed(const SFBool &value) { _closed = value; }

  /**
   * MFVec2f; access: inputOutput. Borrows the stored value.
   * @details Output values for nonlinear interpolation, each corresponding to
   * an input-fraction value in the key array.
   */
  const MFVec2f &getKeyValue() const { return _keyValue.get(); }

  /**
   * Access: inputOutput.
   * @details Output values for nonlinear interpolation, each corresponding to
   * an input-fraction value in the key array.
   */
  void setKeyValue(const MFVec2f &value);

  void setKeyValue(MFVec2f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareKeyValue(const SplinePositionInterpolator2D &source) {
    _keyValue = source._keyValue;
  }

  /**
   * MFVec2f; access: inputOutput. Borrows the stored value.
   * @details Output values for nonlinear interpolation, each corresponding to
   * an input-fraction value in the key array.
   */
  const MFVec2f &getKeyVelocity() const { return _keyVelocity.get(); }

  /**
   * Access: inputOutput.
   * @details Output values for nonlinear interpolation, each corresponding to
   * an input-fraction value in the key array.
   */
  void setKeyVelocity(const MFVec2f &value);

  void setKeyVelocity(MFVec2f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareKeyVelocity(const SplinePositionInterpolator2D &source) {
    _keyVelocity = source._keyVelocity;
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
   * SFVec2f; access: outputOnly. Borrows the stored value.
   * @details Nonlinearly interpolated output value computed by using current
   * time fraction along with corresponding key, keyValue and keyVelocity
   * values.
   */
  const SFVec2f &getValue_changed() const { return _value_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Nonlinearly interpolated output value computed by using current
   * time fraction along with corresponding key, keyValue and keyVelocity
   * values.
   */
  void emitValue_changed(const SFVec2f &value) { _value_changed = value; }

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
  SFBool _closed;

  SharedField<MFVec2f> _keyValue;

  SharedField<MFVec2f> _keyVelocity;

  SFBool _normalizeVelocity;

  SFVec2f _value_changed;
};

} // namespace x3d::nodes
