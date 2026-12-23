#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <functional>
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::MFVec2f;
using x3d::core::NodeVisitor;
using x3d::core::SFFloat;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class EaseInEaseOut
 * @brief EaseInEaseOut enables gradual animation transitions by modifying
 * TimeSensor fraction outputs.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/interpolators.html#EaseInEaseOut
 */
class EaseInEaseOut : public virtual X3DChildNode {
public:
  EaseInEaseOut() noexcept;

  ~EaseInEaseOut();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Interpolation"; }

  static int componentLevel() { return 4; }

  /**
   * MFVec2f; access: inputOutput. Borrows the stored value.
   * @details Array of paired values for easeOut fraction and easeIn fraction
   * within each key interval.
   */
  const MFVec2f &getEaseInEaseOut() const { return _easeInEaseOut.get(); }

  /**
   * Access: inputOutput.
   * @details Array of paired values for easeOut fraction and easeIn fraction
   * within each key interval.
   */
  void setEaseInEaseOut(const MFVec2f &value);

  void setEaseInEaseOut(MFVec2f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareEaseInEaseOut(const EaseInEaseOut &source) {
    _easeInEaseOut = source._easeInEaseOut;
  }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details Definition values for linear-interpolation function input
   * intervals, listed in non-decreasing order and corresponding to
   * easeInEaseOut array.
   */
  const MFFloat &getKey() const { return _key.get(); }

  /**
   * Access: inputOutput.
   * @details Definition values for linear-interpolation function input
   * intervals, listed in non-decreasing order and corresponding to
   * easeInEaseOut array.
   */
  void setKey(const MFFloat &value);

  void setKey(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareKey(const EaseInEaseOut &source) { _key = source._key; }

  /**
   * SFFloat; access: outputOnly. Borrows the stored value.
   * @details Interpolated output value determined by current key time,
   * corresponding easeInEaseOut smoothing intervals, and corresponding key
   * pair.
   */
  const SFFloat &getModifiedFraction_changed() const {
    return _modifiedFraction_changed;
  }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Interpolated output value determined by current key time,
   * corresponding easeInEaseOut smoothing intervals, and corresponding key
   * pair.
   */
  void emitModifiedFraction_changed(const SFFloat &value) {
    _modifiedFraction_changed = value;
  }

  /**
   * SFFloat; access: inputOnly.
   * @details set_fraction selects input fraction for computation of
   * corresponding easeInEaseOut output value, modifiedFraction_changed.
   *          Dispatches to the handler registered via
   * setOnSet_fractionHandler(); a no-op if none is set.
   */
  void onSet_fraction(const SFFloat &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_fractionHandler(std::function<void(const SFFloat &)> handler);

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
  SharedField<MFVec2f> _easeInEaseOut;

  SharedField<MFFloat> _key;

  SFFloat _modifiedFraction_changed;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFFloat &)> _onSet_fractionHandler;
};

} // namespace x3d::nodes
