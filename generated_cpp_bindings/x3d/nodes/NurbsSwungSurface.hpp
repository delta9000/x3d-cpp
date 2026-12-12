#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DParametricGeometryNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class NurbsSwungSurface
 * @brief NurbsSwungSurface contains a profileCurve and a trajectoryCurve
 * [X3DNurbsControlCurveNode].
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#NurbsSwungSurface
 */
class NurbsSwungSurface : public virtual X3DParametricGeometryNode {
public:
  NurbsSwungSurface() noexcept;

  ~NurbsSwungSurface();

  static SFBool getDefaultCcw();

  static SFNode getDefaultProfileCurve();

  static SFBool getDefaultSolid();

  static SFNode getDefaultTrajectoryCurve();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 3; }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details ccw defines clockwise/counterclockwise ordering of vertex
   * coordinates, which in turn defines front/back orientation of polygon
   * normals according to Right-Hand Rule (RHR).
   */
  const SFBool &getCcw() const { return _ccw; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setCcwUnchecked(const SFBool &value) { _ccw = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details 2D curve in the yz-plane that describes the cross-sectional shape
   * of the object.
   */
  const SFNode &getProfileCurve() const { return _profileCurve; }

  /**
   * @details Permitted X3D node types: "X3DNurbsControlCurveNode"
   */
  static const std::vector<std::string> &acceptableProfileCurveNodeTypes();

  /**
   * Access: inputOutput.
   * @details 2D curve in the yz-plane that describes the cross-sectional shape
   * of the object.
   */
  void setProfileCurve(const SFNode &value);

  void setProfileCurve(SFNode &&value);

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

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details 2D curve in the xz-plane that describes path over which to trace
   * the cross-section.
   */
  const SFNode &getTrajectoryCurve() const { return _trajectoryCurve; }

  /**
   * @details Permitted X3D node types: "X3DNurbsControlCurveNode"
   */
  static const std::vector<std::string> &acceptableTrajectoryCurveNodeTypes();

  /**
   * Access: inputOutput.
   * @details 2D curve in the xz-plane that describes path over which to trace
   * the cross-section.
   */
  void setTrajectoryCurve(const SFNode &value);

  void setTrajectoryCurve(SFNode &&value);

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
  SFBool _ccw;

  SFNode _profileCurve;

  SFBool _solid;

  SFNode _trajectoryCurve;
};

} // namespace x3d::nodes
