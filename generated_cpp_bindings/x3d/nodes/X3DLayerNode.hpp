#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DPickableObject.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class X3DLayerNode
 * @brief The X3DLayerNode abstract node type is the base node type for layer
 * nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/layering.html#X3DLayerNode
 */
class X3DLayerNode : public virtual X3DNode, public virtual X3DPickableObject {
public:
  X3DLayerNode();

  virtual ~X3DLayerNode();

  static MFString getDefaultObjectType();

  static SFBool getDefaultPickable();

  static SFNode getDefaultViewport();

  static SFBool getDefaultVisible();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Layering"; }

  static int componentLevel() { return 1; }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFString &getObjectType() const { return _objectType.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setObjectType(const MFString &value);

  void setObjectType(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareObjectType(const X3DLayerNode &source) {
    _objectType = source._objectType;
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getPickable() const { return X3DPickableObject::getPickable(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setPickable(const SFBool &value) {
    X3DPickableObject::setPickable(value);
  }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getViewport() const { return _viewport; }

  /**
   * @details Permitted X3D node types: "X3DViewportNode"
   */
  static const std::vector<std::string> &acceptableViewportNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setViewport(const SFNode &value);

  void setViewport(SFNode &&value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getVisible() const { return _visible; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setVisible(const SFBool &value) { _visible = value; }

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
  SharedField<MFString> _objectType;

  SFNode _viewport;

  SFBool _visible;
};

} // namespace x3d::nodes
