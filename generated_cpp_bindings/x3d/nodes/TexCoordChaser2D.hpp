#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChaserNode.hpp"
#include <functional>
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFVec2f;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class TexCoordChaser2D
 * @brief TexCoordChaser2D generates a series of single floating-point values
 * that progressively change from initial value to destination value.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/followers.html#TexCoordChaser2D
 */
class TexCoordChaser2D : public virtual X3DChaserNode {
public:
  TexCoordChaser2D() noexcept;

  ~TexCoordChaser2D();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Followers"; }

  static int componentLevel() { return 1; }

  /**
   * MFVec2f; access: initializeOnly. Borrows the stored value.
   * @details Initial destination value for this node.
   */
  const MFVec2f &getInitialDestination() const {
    return _initialDestination.get();
  }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setInitialDestinationUnchecked(const MFVec2f &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareInitialDestination(const TexCoordChaser2D &source) {
    _initialDestination = source._initialDestination;
  }

  /**
   * MFVec2f; access: initializeOnly. Borrows the stored value.
   * @details Initial starting value for this node.
   */
  const MFVec2f &getInitialValue() const { return _initialValue.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setInitialValueUnchecked(const MFVec2f &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareInitialValue(const TexCoordChaser2D &source) {
    _initialValue = source._initialValue;
  }

  /**
   * MFVec2f; access: inputOnly.
   * @details set_destination resets destination value of this node.
   *          Dispatches to the handler registered via
   * setOnSet_destinationHandler(); a no-op if none is set.
   */
  void onSet_destination(const MFVec2f &value);

  /**
   * Replaces the prior event callback.
   */
  void
  setOnSet_destinationHandler(std::function<void(const MFVec2f &)> handler);

  /**
   * MFVec2f; access: inputOnly.
   * @details set_value resets current value of this node.
   *          Dispatches to the handler registered via setOnSet_valueHandler();
   *          a no-op if none is set.
   */
  void onSet_value(const MFVec2f &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_valueHandler(std::function<void(const MFVec2f &)> handler);

  /**
   * MFVec2f; access: outputOnly. Borrows the stored value.
   * @details Computed output value that approaches within tolerance of
   * destination value, as determined by elapsed time, order and tau.
   */
  const MFVec2f &getValue_changed() const { return _value_changed.get(); }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Computed output value that approaches within tolerance of
   * destination value, as determined by elapsed time, order and tau.
   */
  void emitValue_changed(const MFVec2f &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareValue_changed(const TexCoordChaser2D &source) {
    _value_changed = source._value_changed;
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

private:
  SharedField<MFVec2f> _initialDestination;

  SharedField<MFVec2f> _initialValue;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFVec2f &)> _onSet_destinationHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFVec2f &)> _onSet_valueHandler;

  SharedField<MFVec2f> _value_changed;
};

} // namespace x3d::nodes
