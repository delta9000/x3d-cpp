#pragma once

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <any>
#include <functional>
#include <stdexcept>

#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DMetadataObject.hpp"

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::X3DVersion;

/**
 * @class MetadataFloat
 * @brief The metadata provided by this node is contained in the
 * single-precision floating point numbers of the value field.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/core.html#MetadataFloat
 */
class MetadataFloat : public virtual X3DNode, public virtual X3DMetadataObject {
public:
  MetadataFloat() = default;

  ~MetadataFloat() = default;

  static std::string getContainerFieldType() {
    return "containerFieldChoicesMetadata";
  }

  static std::string getDefaultContainerField() { return "value"; }

  static std::string componentName() { return "Core"; }

  static int componentLevel() { return 1; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details The value attribute is a strictly typed data array providing
   * relevant metadata information.
   */
  const MFFloat &getValue() const { return _value; }

  /**
   * Access: inputOutput.
   * @details The value attribute is a strictly typed data array providing
   * relevant metadata information.
   */
  void setValue(const MFFloat &value) { _value = value; }

  void setValue(MFFloat &&value) { _value = std::move(value); }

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
  MFFloat _value{};
};

} // namespace x3d::nodes
