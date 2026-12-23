#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DVertexAttributeNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFMatrix4f;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Matrix4VertexAttribute
 * @brief Matrix4VertexAttribute defines a set of per-vertex 4x4 matrix
 * attributes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shaders.html#Matrix4VertexAttribute
 */
class Matrix4VertexAttribute : public virtual X3DVertexAttributeNode {
public:
  Matrix4VertexAttribute() noexcept;

  ~Matrix4VertexAttribute();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "attrib"; }

  static std::string componentName() { return "Shaders"; }

  static int componentLevel() { return 1; }

  /**
   * MFMatrix4f; access: inputOutput. Borrows the stored value.
   * @details value specifies an arbitrary collection of matrix values that will
   * be passed to the shader as per-vertex information.
   */
  const MFMatrix4f &getValue() const { return _value.get(); }

  /**
   * Access: inputOutput.
   * @details value specifies an arbitrary collection of matrix values that will
   * be passed to the shader as per-vertex information.
   */
  void setValue(const MFMatrix4f &value);

  void setValue(MFMatrix4f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareValue(const Matrix4VertexAttribute &source) {
    _value = source._value;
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
  SharedField<MFMatrix4f> _value;
};

} // namespace x3d::nodes
