#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include "x3d/nodes/X3DPrototypeInstance.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFString;
using x3d::core::X3DVersion;

/**
 * @class ProtoInstance
 * @brief ProtoInstance can override field default values via fieldValue
 * initializations. Non-recursive nested ProtoInstance and ProtoDeclare
 * statements are allowed within a ProtoDeclare.
 * @details
 * https://www.web3d.org/documents/specifications/19776-1/V3.3/Part01/concepts.html#ProtoInstanceAndFieldValueStatement
 */
class ProtoInstance : public virtual X3DPrototypeInstance,
                      public virtual X3DChildNode {
public:
  ProtoInstance() noexcept;

  ~ProtoInstance();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Core"; }

  static int componentLevel() { return 2; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Include fieldValue statements if this ProtoInstance overrides
   * default values in any of the original field declarations.
   */
  const MFNode &getFieldValue() const { return _fieldValue; }

  /**
   * @details Permitted X3D node types: "fieldValue"
   */
  static const std::vector<std::string> &acceptableFieldValueNodeTypes();

  /**
   * Access: inputOutput.
   * @details Include fieldValue statements if this ProtoInstance overrides
   * default values in any of the original field declarations.
   */
  void setFieldValue(const MFNode &value);

  void setFieldValue(MFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details name of the prototype node being instanced.
   */
  const SFString &getName() const { return _name; }

  /**
   * Access: inputOutput.
   * @details name of the prototype node being instanced.
   */
  void setName(const SFString &value);

  void setName(SFString &&value);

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
  MFNode _fieldValue;

  SFString _name;
};

} // namespace x3d::nodes
