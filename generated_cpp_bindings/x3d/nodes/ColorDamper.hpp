#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DDamperNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFColor;
using x3d::core::X3DVersion;

/**
 * @class ColorDamper
 * @brief ColorDamper generates a series of RGB color values that progressively
 * change from initial value to destination value.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/followers.html#ColorDamper
 */
class ColorDamper : public virtual X3DDamperNode {
public:
  ColorDamper() noexcept;

  ~ColorDamper();

  static SFColor getDefaultInitialDestination();

  static SFColor getDefaultInitialValue();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Followers"; }

  static int componentLevel() { return 1; }

  /**
   * SFColor; access: initializeOnly. Borrows the stored value.
   * @details Initial destination value for this node.
   */
  const SFColor &getInitialDestination() const { return _initialDestination; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setInitialDestinationUnchecked(const SFColor &value) {
    _initialDestination = value;
  }

  /**
   * SFColor; access: initializeOnly. Borrows the stored value.
   * @details Initial starting value for this node.
   */
  const SFColor &getInitialValue() const { return _initialValue; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setInitialValueUnchecked(const SFColor &value) { _initialValue = value; }

  /**
   * SFColor; access: inputOnly.
   * @details set_destination resets destination value of this node.
   *          Dispatches to the handler registered via
   * setOnSet_destinationHandler(); a no-op if none is set.
   */
  void onSet_destination(const SFColor &value);

  /**
   * Replaces the prior event callback.
   */
  void
  setOnSet_destinationHandler(std::function<void(const SFColor &)> handler);

  /**
   * SFColor; access: inputOnly.
   * @details set_value resets current value of this node.
   *          Dispatches to the handler registered via setOnSet_valueHandler();
   *          a no-op if none is set.
   */
  void onSet_value(const SFColor &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnSet_valueHandler(std::function<void(const SFColor &)> handler);

  /**
   * SFColor; access: outputOnly. Borrows the stored value.
   * @details Computed output value that approaches within tolerance of
   * destination value, as determined by elapsed time, order and tau.
   */
  const SFColor &getValue_changed() const { return _value_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Computed output value that approaches within tolerance of
   * destination value, as determined by elapsed time, order and tau.
   */
  void emitValue_changed(const SFColor &value) { _value_changed = value; }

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
  static void checkRangesInitialDestination(const SFColor &value,
                                            const std::string &nodeType,
                                            const std::string &defName,
                                            std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesInitialValue(const SFColor &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out);

private:
  SFColor _initialDestination;

  SFColor _initialValue;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFColor &)> _onSet_destinationHandler;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const SFColor &)> _onSet_valueHandler;

  SFColor _value_changed;
};

} // namespace x3d::nodes
