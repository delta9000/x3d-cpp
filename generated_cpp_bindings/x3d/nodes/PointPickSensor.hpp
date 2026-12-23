#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DPickSensorNode.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFVec3f;
using x3d::core::NodeVisitor;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class PointPickSensor
 * @brief PointPickSensor tests one or more pickingGeometry points in space as
 * lying inside the provided pickTarget geometry.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/picking.html#PointPickSensor
 */
class PointPickSensor : public virtual X3DPickSensorNode {
public:
  PointPickSensor();

  ~PointPickSensor();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Picking"; }

  static int componentLevel() { return 1; }

  /**
   * MFVec3f; access: outputOnly. Borrows the stored value.
   * @details Output event containing 3D points on surface of underlying
   * pickingGeometry computed by the picking intersection computations, given in
   * the local coordinate system.
   */
  const MFVec3f &getPickedPoint() const { return _pickedPoint.get(); }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details Output event containing 3D points on surface of underlying
   * pickingGeometry computed by the picking intersection computations, given in
   * the local coordinate system.
   */
  void emitPickedPoint(const MFVec3f &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void sharePickedPoint(const PointPickSensor &source) {
    _pickedPoint = source._pickedPoint;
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
  SharedField<MFVec3f> _pickedPoint;
};

} // namespace x3d::nodes
