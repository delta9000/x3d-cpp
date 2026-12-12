#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::SFString;
using x3d::core::X3DVersion;

/**
 * @class X3DFontStyleNode
 * @brief Base type for all font style nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/text.html#X3DFontStyleNode
 */
class X3DFontStyleNode : public virtual X3DNode {
public:
  X3DFontStyleNode() noexcept;

  virtual ~X3DFontStyleNode();

  static SFNode getDefaultIS();

  static SFNode getDefaultMetadata();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Text"; }

  static int componentLevel() { return 1; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The class attribute on each X3D node and statement is a
   * space-separated list of classes, reserved for use by Cascading Style Sheets
   * (CSS) and XML stylesheets.
   */
  const SFString &getClass_() const { return _class_; }

  /**
   * Access: inputOutput.
   * @details The class attribute on each X3D node and statement is a
   * space-separated list of classes, reserved for use by Cascading Style Sheets
   * (CSS) and XML stylesheets.
   */
  void setClass_(const SFString &value);

  void setClass_(SFString &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details The id attribute on each X3D node and statement is considered a
   * unique identifier when used as part of an encompassing HTML/DOM context.
   */
  const SFString &getId() const { return _id; }

  /**
   * Access: inputOutput.
   * @details The id attribute on each X3D node and statement is considered a
   * unique identifier when used as part of an encompassing HTML/DOM context.
   */
  void setId(const SFString &value);

  void setId(SFString &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getIS() const { return _IS; }

  /**
   * @details Permitted X3D node types: "IS"
   */
  static const std::vector<std::string> &acceptableISNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setIS(const SFNode &value);

  void setIS(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getMetadata() const { return _metadata; }

  /**
   * @details Permitted X3D node types: "X3DMetadataObject"
   */
  static const std::vector<std::string> &acceptableMetadataNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setMetadata(const SFNode &value);

  void setMetadata(SFNode &&value);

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
  SFString _class_;

  SFString _id;

  SFNode _IS;

  SFNode _metadata;
};

} // namespace x3d::nodes
