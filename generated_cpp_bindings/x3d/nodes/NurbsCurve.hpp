#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DParametricGeometryNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFDouble;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFInt32;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class NurbsCurve
 * @brief NurbsCurve is a 3D curve analogous to NurbsPatchSurface.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#NurbsCurve
 */
class NurbsCurve : public virtual X3DParametricGeometryNode {
public:
  NurbsCurve() noexcept;

  ~NurbsCurve();

  static SFBool getDefaultClosed();

  static SFNode getDefaultControlPoint();

  static SFInt32 getDefaultOrder();

  static SFInt32 getDefaultTessellation();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 1; }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details Whether or not the curve is closed (i.
   */
  const SFBool &getClosed() const { return _closed; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setClosedUnchecked(const SFBool &value) { _closed = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Optional single contained Coordinate or CoordinateDouble node that
   * can specify control points for NURBS geometry definitions.
   */
  const SFNode &getControlPoint() const { return _controlPoint; }

  /**
   * @details Permitted X3D node types: "Coordinate", "CoordinateDouble"
   */
  static const std::vector<std::string> &acceptableControlPointNodeTypes();

  /**
   * Access: inputOutput.
   * @details Optional single contained Coordinate or CoordinateDouble node that
   * can specify control points for NURBS geometry definitions.
   */
  void setControlPoint(const SFNode &value);

  void setControlPoint(SFNode &&value);

  /**
   * MFDouble; access: initializeOnly. Borrows the stored value.
   * @details knot vector, where size = number of control points + order of
   * curve.
   */
  const MFDouble &getKnot() const { return _knot.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setKnotUnchecked(const MFDouble &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareKnot(const NurbsCurve &source) { _knot = source._knot; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details define order of surface by polynomials of degree = order-1.
   */
  const SFInt32 &getOrder() const { return _order; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setOrderUnchecked(const SFInt32 &value) { _order = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details hint for surface tessellation.
   */
  const SFInt32 &getTessellation() const { return _tessellation; }

  /**
   * Access: inputOutput.
   * @details hint for surface tessellation.
   */
  void setTessellation(const SFInt32 &value) { _tessellation = value; }

  /**
   * MFDouble; access: inputOutput. Borrows the stored value.
   * @details Vector assigning relative weight value to each control point.
   */
  const MFDouble &getWeight() const { return _weight.get(); }

  /**
   * Access: inputOutput.
   * @details Vector assigning relative weight value to each control point.
   */
  void setWeight(const MFDouble &value);

  void setWeight(MFDouble &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setWeight() for range validation.
   */

  void setWeightUnchecked(const MFDouble &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareWeight(const NurbsCurve &source) { _weight = source._weight; }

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
  static void checkRangesOrder(const SFInt32 &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesWeight(const MFDouble &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

private:
  static void validateWeight(const MFDouble &value);

  SFBool _closed;

  SFNode _controlPoint;

  SharedField<MFDouble> _knot;

  SFInt32 _order;

  SFInt32 _tessellation;

  SharedField<MFDouble> _weight;
};

} // namespace x3d::nodes
