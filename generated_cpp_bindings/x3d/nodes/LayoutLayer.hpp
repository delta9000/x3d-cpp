#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DLayerNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class LayoutLayer
 * @brief LayoutLayer is a Grouping node that can contain most nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/layout.html#LayoutLayer
 */
class LayoutLayer : public virtual X3DLayerNode {
public:
  LayoutLayer();

  ~LayoutLayer();

  static SFNode getDefaultLayout();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "layers"; }

  static std::string componentName() { return "Layout"; }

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
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Grouping nodes contain an ordered list of children nodes.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "X3DChildNode"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details Grouping nodes contain an ordered list of children nodes.
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details The layout field contains an X3DLayoutNode node that provides the
   * information required to locate and size the layout region of the
   * LayoutGroup node relative to its parent’s layout region, and also to scale
   * the contents of the LayoutGroup.
   */
  const SFNode &getLayout() const { return _layout; }

  /**
   * @details Permitted X3D node types: "X3DLayoutNode"
   */
  static const std::vector<std::string> &acceptableLayoutNodeTypes();

  /**
   * Access: inputOutput.
   * @details The layout field contains an X3DLayoutNode node that provides the
   * information required to locate and size the layout region of the
   * LayoutGroup node relative to its parent’s layout region, and also to scale
   * the contents of the LayoutGroup.
   */
  void setLayout(const SFNode &value);

  void setLayout(SFNode &&value);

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

  SFNode _layout;

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFNode &)> _onRemoveChildrenHandler;
};

} // namespace x3d::nodes
