#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <functional>
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::X3DVersion;

/**
 * @class Contour2D
 * @brief Contour2D groups a set of curve segments into a composite contour.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#Contour2D
 */
class Contour2D : public virtual X3DNode {
public:
  Contour2D() noexcept;

  ~Contour2D();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "trimmingContour"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 4; }

  /**
   * @details Permitted X3D node types: "NurbsCurve2D", "ContourPolyline2D"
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
   * @details The children form a closed loop with first point of first child
   * repeated as last point of last child, and the last point of a segment
   * repeated as first point of the consecutive one.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "NurbsCurve2D", "ContourPolyline2D"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details The children form a closed loop with first point of first child
   * repeated as last point of last child, and the last point of a segment
   * repeated as first point of the consecutive one.
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

  /**
   * @details Permitted X3D node types: "NurbsCurve2D", "ContourPolyline2D"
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

  /**
   * Empty callbacks leave input events unhandled.
   */
  std::function<void(const MFNode &)> _onRemoveChildrenHandler;
};

} // namespace x3d::nodes
