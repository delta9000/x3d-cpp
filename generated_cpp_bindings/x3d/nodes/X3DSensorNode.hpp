#pragma once

#include "x3d/core/X3DFieldStorage.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFString;
using x3d::core::X3DVersion;

/**
 * @class X3DSensorNode
 * @brief Base type for all sensors.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/core.html#X3DSensorNode
 */
class X3DSensorNode : public virtual X3DChildNode,
                      protected virtual core::field_storage::DescriptionStorage,
                      protected virtual core::field_storage::IsActiveStorage {
public:
  X3DSensorNode() noexcept;

  virtual ~X3DSensorNode();

  static SFBool getDefaultEnabled();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Core"; }

  static int componentLevel() { return 1; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getEnabled() const { return _enabled; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setEnabled(const SFBool &value) { _enabled = value; }

  /**
   * SFBool; access: outputOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getIsActive() const { return _isActive; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitIsActive(const SFBool &value) { _isActive = value; }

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
  SFBool _enabled;
};

} // namespace x3d::nodes
