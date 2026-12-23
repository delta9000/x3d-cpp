#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFVec2d;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class X3DNurbsControlCurveNode
 * @brief Base type for all nodes that provide control curve information in 2D
 * space.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#X3DNurbsControlCurveNode
 */
class X3DNurbsControlCurveNode : public virtual X3DNode {
public:
  X3DNurbsControlCurveNode() noexcept;

  virtual ~X3DNurbsControlCurveNode();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 1; }

  /**
   * MFVec2d; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFVec2d &getControlPoint() const { return _controlPoint.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setControlPoint(const MFVec2d &value);

  void setControlPoint(MFVec2d &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareControlPoint(const X3DNurbsControlCurveNode &source) {
    _controlPoint = source._controlPoint;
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
  SharedField<MFVec2d> _controlPoint;
};

} // namespace x3d::nodes
