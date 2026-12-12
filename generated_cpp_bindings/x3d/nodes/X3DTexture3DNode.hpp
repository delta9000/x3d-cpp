#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSingleTextureNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class X3DTexture3DNode
 * @brief Base type for all nodes that specify 3D sources for texture images.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/texture3D.html#X3DTexture3DNode
 */
class X3DTexture3DNode : public virtual X3DSingleTextureNode {
public:
  X3DTexture3DNode() noexcept;

  virtual ~X3DTexture3DNode();

  static SFBool getDefaultRepeatR();

  static SFBool getDefaultRepeatS();

  static SFBool getDefaultRepeatT();

  static SFNode getDefaultTextureProperties();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Texturing3D"; }

  static int componentLevel() { return 1; }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getRepeatR() const { return _repeatR; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setRepeatRUnchecked(const SFBool &value) { _repeatR = value; }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getRepeatS() const { return _repeatS; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setRepeatSUnchecked(const SFBool &value) { _repeatS = value; }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getRepeatT() const { return _repeatT; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setRepeatTUnchecked(const SFBool &value) { _repeatT = value; }

  /**
   * SFNode; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFNode &getTextureProperties() const { return _textureProperties; }

  /**
   * @details Permitted X3D node types: "TextureProperties"
   */
  static const std::vector<std::string> &acceptableTexturePropertiesNodeTypes();

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setTexturePropertiesUnchecked(const SFNode &value);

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
  SFBool _repeatR;

  SFBool _repeatS;

  SFBool _repeatT;

  SFNode _textureProperties;
};

} // namespace x3d::nodes
