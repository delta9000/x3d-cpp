#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class MetadataInteger
 * @brief The metadata provided by this node is contained in the integer numbers
 * of the value field.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/core.html#MetadataInteger
 */
class MetadataInteger : public virtual X3DNode,
                        public virtual X3DMetadataObject {
public:
  MetadataInteger() noexcept;

  ~MetadataInteger();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "value"; }

  static std::string componentName() { return "Core"; }

  static int componentLevel() { return 1; }

  /**
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details The value attribute is a strictly typed data array providing
   * relevant metadata information.
   */
  const MFInt32 &getValue() const { return _value.get(); }

  /**
   * Access: inputOutput.
   * @details The value attribute is a strictly typed data array providing
   * relevant metadata information.
   */
  void setValue(const MFInt32 &value);

  void setValue(MFInt32 &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareValue(const MetadataInteger &source) { _value = source._value; }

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
  SharedField<MFInt32> _value;
};

} // namespace x3d::nodes
