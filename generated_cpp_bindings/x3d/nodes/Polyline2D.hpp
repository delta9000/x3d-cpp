#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFVec2f;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Polyline2D
 * @brief Polyline2D is a geometry node that defines a connected set of vertices
 * in a contiguous set of line segments in X-Y plane.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geometry2D.html#Polyline2D
 */
class Polyline2D : public virtual X3DGeometryNode {
public:
  Polyline2D() noexcept;

  ~Polyline2D();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Geometry2D"; }

  static int componentLevel() { return 1; }

  /**
   * MFVec2f; access: initializeOnly. Borrows the stored value.
   * @details Coordinates of vertices connected into contiguous Polyline2D.
   */
  const MFVec2f &getLineSegments() const { return _lineSegments.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setLineSegmentsUnchecked(const MFVec2f &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareLineSegments(const Polyline2D &source) {
    _lineSegments = source._lineSegments;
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
  SharedField<MFVec2f> _lineSegments;
};

} // namespace x3d::nodes
