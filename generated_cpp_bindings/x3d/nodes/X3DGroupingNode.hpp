#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class X3DGroupingNode
 * @brief Grouping nodes can contain other nodes as children, thus making up the
 * backbone of a scene graph.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/grouping.html#X3DGroupingNode
 */
class X3DGroupingNode : public virtual X3DChildNode,
                        public virtual X3DBoundedObject {
public:
  X3DGroupingNode() noexcept;

  virtual ~X3DGroupingNode();

  static SFVec3f getDefaultBboxCenter();

  static SFBool getDefaultBboxDisplay();

  static SFVec3f getDefaultBboxSize();

  static SFBool getDefaultVisible();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Grouping"; }

  static int componentLevel() { return 1; }

  /**
   * @details Permitted X3D node types: "X3DChildNode"
   */
  static const std::vector<std::string> &acceptableAddChildrenNodeTypes();

  /**
   * MFNode; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via
   * setOnAddChildrenHandler(); a no-op if none is set.
   */
  void onAddChildren(const MFNode &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnAddChildrenHandler(std::function<void(const MFNode &)> handler);

  /**
   * SFVec3f; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getBboxCenter() const {
    return X3DBoundedObject::getBboxCenter();
  }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setBboxCenterUnchecked(const SFVec3f &value) {
    X3DBoundedObject::setBboxCenterUnchecked(value);
  }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getBboxDisplay() const {
    return X3DBoundedObject::getBboxDisplay();
  }

  /**
   * Access: inputOutput.
   * @details
   */
  void setBboxDisplay(const SFBool &value) {
    X3DBoundedObject::setBboxDisplay(value);
  }

  /**
   * SFVec3f; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getBboxSize() const { return X3DBoundedObject::getBboxSize(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setBboxSizeUnchecked(const SFVec3f &value) {
    X3DBoundedObject::setBboxSizeUnchecked(value);
  }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "X3DChildNode"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

  /**
   * @details Permitted X3D node types: "X3DChildNode"
   */
  static const std::vector<std::string> &acceptableRemoveChildrenNodeTypes();

  /**
   * MFNode; access: inputOnly.
   * @details
   *          Dispatches to the handler registered via
   * setOnRemoveChildrenHandler(); a no-op if none is set.
   */
  void onRemoveChildren(const MFNode &value);

  /**
   * Replaces the prior event callback.
   */
  void setOnRemoveChildrenHandler(std::function<void(const MFNode &)> handler);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getVisible() const { return X3DBoundedObject::getVisible(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setVisible(const SFBool &value) { X3DBoundedObject::setVisible(value); }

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
  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFNode &)> _onAddChildrenHandler;

  MFNode _children;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFNode &)> _onRemoveChildrenHandler;
};

} // namespace x3d::nodes
