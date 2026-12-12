#pragma once

#include "x3d/nodes/X3DNurbsControlCurveNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::X3DVersion;

/**
 * @class ContourPolyline2D
 * @brief ContourPolyline2D defines a linear curve segment as part of a trimming
 * contour in the u-v domain of a NURBS surface.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#ContourPolyline2D
 */
class ContourPolyline2D : public virtual X3DNurbsControlCurveNode {
public:
  ContourPolyline2D() noexcept;

  ~ContourPolyline2D();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 3; }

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
};

} // namespace x3d::nodes
