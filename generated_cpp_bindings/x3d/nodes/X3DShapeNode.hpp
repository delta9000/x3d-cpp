#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFNode;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class X3DShapeNode
 * @brief Base type for all Shape nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#X3DShapeNode
 */
class X3DShapeNode : public virtual X3DChildNode,
                     public virtual X3DBoundedObject {
public:
  X3DShapeNode() noexcept;

  virtual ~X3DShapeNode();

  static SFNode getDefaultAppearance();

  static SFVec3f getDefaultBboxCenter();

  static SFBool getDefaultBboxDisplay();

  static SFVec3f getDefaultBboxSize();

  static SFBool getDefaultCastShadow();

  static SFNode getDefaultGeometry();

  static SFBool getDefaultVisible();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 1; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getAppearance() const { return _appearance; }

  /**
   * @details Permitted X3D node types: "X3DAppearanceNode"
   */
  static const std::vector<std::string> &acceptableAppearanceNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setAppearance(const SFNode &value);

  void setAppearance(SFNode &&value);

  /**
   * SFVec3f; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getBboxCenter() const { return _bboxCenter; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setBboxCenterUnchecked(const SFVec3f &value) { _bboxCenter = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getBboxDisplay() const { return _bboxDisplay; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setBboxDisplay(const SFBool &value) { _bboxDisplay = value; }

  /**
   * SFVec3f; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getBboxSize() const { return _bboxSize; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setBboxSizeUnchecked(const SFVec3f &value) { _bboxSize = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getCastShadow() const { return _castShadow; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setCastShadow(const SFBool &value) { _castShadow = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getGeometry() const { return _geometry; }

  /**
   * @details Permitted X3D node types: "X3DGeometryNode"
   */
  static const std::vector<std::string> &acceptableGeometryNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setGeometry(const SFNode &value);

  void setGeometry(SFNode &&value);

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
  SFNode _appearance;

  SFVec3f _bboxCenter;

  SFBool _bboxDisplay;

  SFVec3f _bboxSize;

  SFBool _castShadow;

  SFNode _geometry;

  SFBool _visible;
};

} // namespace x3d::nodes
