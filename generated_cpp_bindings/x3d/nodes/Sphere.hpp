#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometryNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class Sphere
 * @brief Sphere is a geometry node, representing a perfectly round geometrical
 * object that is the surface of a completely round ball.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geometry3D.html#Sphere
 */
class Sphere : public virtual X3DGeometryNode {
public:
  Sphere() noexcept;

  ~Sphere();

  static SFFloat getDefaultRadius();

  static SFBool getDefaultSolid();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Geometry3D"; }

  static int componentLevel() { return 1; }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details Size in meters.
   */
  const SFFloat &getRadius() const { return _radius; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setRadiusUnchecked(const SFFloat &value) { _radius = value; }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Setting solid true means draw only one side of polygons (backface
   * culling on), setting solid false means draw both sides of polygons
   * (backface culling off).
   */
  const SFBool &getSolid() const { return _solid; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSolidUnchecked(const SFBool &value) { _solid = value; }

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

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesRadius(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

private:
  SFFloat _radius;

  SFBool _solid;
};

} // namespace x3d::nodes
