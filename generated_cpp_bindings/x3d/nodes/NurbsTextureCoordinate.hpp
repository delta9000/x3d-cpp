#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFDouble;
using x3d::core::MFVec2f;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFInt32;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class NurbsTextureCoordinate
 * @brief NurbsTextureCoordinate describes a 3D NURBS surface in the parametric
 * domain of its surface host, specifying mapping of texture onto the surface.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#NurbsTextureCoordinate
 */
class NurbsTextureCoordinate : public virtual X3DNode {
public:
  NurbsTextureCoordinate() noexcept;

  ~NurbsTextureCoordinate();

  static SFInt32 getDefaultUDimension();

  static SFInt32 getDefaultUOrder();

  static SFInt32 getDefaultVDimension();

  static SFInt32 getDefaultVOrder();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "texCoord"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 1; }

  /**
   * MFVec2f; access: inputOutput. Borrows the stored value.
   * @details controlPoint defines a set of control points of dimension
   * uDimension by vDimension, and defines a mesh where the points do not have
   * uniform spacing.
   */
  const MFVec2f &getControlPoint() const { return _controlPoint.get(); }

  /**
   * Access: inputOutput.
   * @details controlPoint defines a set of control points of dimension
   * uDimension by vDimension, and defines a mesh where the points do not have
   * uniform spacing.
   */
  void setControlPoint(const MFVec2f &value);

  void setControlPoint(MFVec2f &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareControlPoint(const NurbsTextureCoordinate &source) {
    _controlPoint = source._controlPoint;
  }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Number of control points in u dimension.
   */
  const SFInt32 &getUDimension() const { return _uDimension; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setUDimensionUnchecked(const SFInt32 &value) { _uDimension = value; }

  /**
   * MFDouble; access: initializeOnly. Borrows the stored value.
   * @details Knot vector, where size = number of control points + order of
   * curve.
   */
  const MFDouble &getUKnot() const { return _uKnot.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setUKnotUnchecked(const MFDouble &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareUKnot(const NurbsTextureCoordinate &source) {
    _uKnot = source._uKnot;
  }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Define order of surface by polynomials of degree = order-1.
   */
  const SFInt32 &getUOrder() const { return _uOrder; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setUOrderUnchecked(const SFInt32 &value) { _uOrder = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Number of control points in v dimension.
   */
  const SFInt32 &getVDimension() const { return _vDimension; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setVDimensionUnchecked(const SFInt32 &value) { _vDimension = value; }

  /**
   * MFDouble; access: initializeOnly. Borrows the stored value.
   * @details Knot vector, where size = number of control points + order of
   * curve.
   */
  const MFDouble &getVKnot() const { return _vKnot.get(); }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setVKnotUnchecked(const MFDouble &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareVKnot(const NurbsTextureCoordinate &source) {
    _vKnot = source._vKnot;
  }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details Define order of surface by polynomials of degree = order-1.
   */
  const SFInt32 &getVOrder() const { return _vOrder; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setVOrderUnchecked(const SFInt32 &value) { _vOrder = value; }

  /**
   * MFDouble; access: inputOutput. Borrows the stored value.
   * @details Output values for linear interpolation, each corresponding to
   * knots.
   */
  const MFDouble &getWeight() const { return _weight.get(); }

  /**
   * Access: inputOutput.
   * @details Output values for linear interpolation, each corresponding to
   * knots.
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
  void shareWeight(const NurbsTextureCoordinate &source) {
    _weight = source._weight;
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

  void validateRanges(std::vector<RangeDiagnostic> &out) const override;

protected:
  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesUDimension(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesUOrder(const SFInt32 &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesVDimension(const SFInt32 &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesVOrder(const SFInt32 &value,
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

  SharedField<MFVec2f> _controlPoint;

  SFInt32 _uDimension;

  SharedField<MFDouble> _uKnot;

  SFInt32 _uOrder;

  SFInt32 _vDimension;

  SharedField<MFDouble> _vKnot;

  SFInt32 _vOrder;

  SharedField<MFDouble> _weight;
};

} // namespace x3d::nodes
