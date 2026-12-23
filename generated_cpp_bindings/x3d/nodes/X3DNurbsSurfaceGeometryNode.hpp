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
 * @class X3DNurbsSurfaceGeometryNode
 * @brief Abstract geometry type for all types of NURBS surfaces.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/nurbs.html#X3DNurbsSurfaceGeometryNode
 */
class X3DNurbsSurfaceGeometryNode : public virtual X3DParametricGeometryNode {
public:
  X3DNurbsSurfaceGeometryNode() noexcept;

  virtual ~X3DNurbsSurfaceGeometryNode();

  static SFNode getDefaultControlPoint();

  static SFBool getDefaultSolid();

  static SFNode getDefaultTexCoord();

  static SFBool getDefaultUClosed();

  static SFInt32 getDefaultUDimension();

  static SFInt32 getDefaultUOrder();

  static SFInt32 getDefaultUTessellation();

  static SFBool getDefaultVClosed();

  static SFInt32 getDefaultVDimension();

  static SFInt32 getDefaultVOrder();

  static SFInt32 getDefaultVTessellation();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "NURBS"; }

  static int componentLevel() { return 1; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getControlPoint() const { return _controlPoint; }

  /**
   * @details Permitted X3D node types: "Coordinate", "CoordinateDouble"
   */
  static const std::vector<std::string> &acceptableControlPointNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setControlPoint(const SFNode &value);

  void setControlPoint(SFNode &&value);

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getSolid() const { return _solid; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSolidUnchecked(const SFBool &value) { _solid = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getTexCoord() const { return _texCoord; }

  /**
   * @details Permitted X3D node types: "X3DSingleTextureCoordinateNode",
   * "NurbsTextureCoordinate"
   */
  static const std::vector<std::string> &acceptableTexCoordNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setTexCoord(const SFNode &value);

  void setTexCoord(SFNode &&value);

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getUClosed() const { return _uClosed; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setUClosedUnchecked(const SFBool &value) { _uClosed = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFInt32 &getUDimension() const { return _uDimension; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setUDimensionUnchecked(const SFInt32 &value) { _uDimension = value; }

  /**
   * MFDouble; access: initializeOnly. Borrows the stored value.
   * @details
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
  void shareUKnot(const X3DNurbsSurfaceGeometryNode &source) {
    _uKnot = source._uKnot;
  }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFInt32 &getUOrder() const { return _uOrder; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setUOrderUnchecked(const SFInt32 &value) { _uOrder = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFInt32 &getUTessellation() const { return _uTessellation; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setUTessellation(const SFInt32 &value) { _uTessellation = value; }

  /**
   * SFBool; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFBool &getVClosed() const { return _vClosed; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setVClosedUnchecked(const SFBool &value) { _vClosed = value; }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFInt32 &getVDimension() const { return _vDimension; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setVDimensionUnchecked(const SFInt32 &value) { _vDimension = value; }

  /**
   * MFDouble; access: initializeOnly. Borrows the stored value.
   * @details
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
  void shareVKnot(const X3DNurbsSurfaceGeometryNode &source) {
    _vKnot = source._vKnot;
  }

  /**
   * SFInt32; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFInt32 &getVOrder() const { return _vOrder; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setVOrderUnchecked(const SFInt32 &value) { _vOrder = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFInt32 &getVTessellation() const { return _vTessellation; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setVTessellation(const SFInt32 &value) { _vTessellation = value; }

  /**
   * MFDouble; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFDouble &getWeight() const { return _weight.get(); }

  /**
   * Access: inputOutput.
   * @details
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
  void shareWeight(const X3DNurbsSurfaceGeometryNode &source) {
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

  SFNode _controlPoint;

  SFBool _solid;

  SFNode _texCoord;

  SFBool _uClosed;

  SFInt32 _uDimension;

  SharedField<MFDouble> _uKnot;

  SFInt32 _uOrder;

  SFInt32 _uTessellation;

  SFBool _vClosed;

  SFInt32 _vDimension;

  SharedField<MFDouble> _vKnot;

  SFInt32 _vOrder;

  SFInt32 _vTessellation;

  SharedField<MFDouble> _weight;
};

} // namespace x3d::nodes
