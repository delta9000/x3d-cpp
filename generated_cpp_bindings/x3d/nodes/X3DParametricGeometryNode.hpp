#pragma once

#include "x3d/nodes/X3DGeometryNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::X3DVersion;

/**
 * @class X3DParametricGeometryNode
 * @brief Base type for all geometry node types that are created parametrically
 * and use control points to describe the final shape of the surface.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#X3DParametricGeometryNode
 */
class X3DParametricGeometryNode : public virtual X3DGeometryNode {
public:
  X3DParametricGeometryNode() noexcept;

  virtual ~X3DParametricGeometryNode();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 1; }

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
