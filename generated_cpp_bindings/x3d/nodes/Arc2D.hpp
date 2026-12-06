#pragma once

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <any>
#include <functional>
#include <stdexcept>

#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DGeometryNode.hpp"

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class Arc2D
 * @brief Arc2D is a line-based geometry node that defines a linear circular arc
 * with center (0,0) in X-Y plane, with angles measured starting at positive
 * x-axis and sweeping towards positive y-axis.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geometry2D.html#Arc2D
 */
class Arc2D : public virtual X3DGeometryNode {
public:
  Arc2D() = default;

  ~Arc2D() = default;

  static SFFloat getDefaultEndAngle() { return 1.570796f; }

  static SFFloat getDefaultRadius() { return 1; }

  static SFFloat getDefaultStartAngle() { return 0; }

  static std::string getContainerFieldType() { return "xs:NMTOKEN"; }

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Geometry2D"; }

  static int componentLevel() { return 2; }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details Arc extends from startAngle counterclockwise to endAngle, in
   * radians.
   */
  const SFFloat &getEndAngle() const { return _endAngle; }
  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */
  void setEndAngleUnchecked(const SFFloat &value) { _endAngle = value; }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details circle radius, of which the arc is a portion.
   */
  const SFFloat &getRadius() const { return _radius; }
  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */
  void setRadiusUnchecked(const SFFloat &value) { _radius = value; }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details Arc extends from startAngle counterclockwise to endAngle, in
   * radians.
   */
  const SFFloat &getStartAngle() const { return _startAngle; }
  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */
  void setStartAngleUnchecked(const SFFloat &value) { _startAngle = value; }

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
  static void checkRangesEndAngle(const SFFloat &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesRadius(const SFFloat &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

  /**
   * @brief Non-throwing range check: appends a RangeDiagnostic per out-of-range
   *        component. Used by validateRanges() to surface lenient-read values.
   */
  static void checkRangesStartAngle(const SFFloat &value,
                                    const std::string &nodeType,
                                    const std::string &defName,
                                    std::vector<RangeDiagnostic> &out);

private:
  SFFloat _endAngle{1.570796f};

  SFFloat _radius{1};

  SFFloat _startAngle{0};
};

} // namespace x3d::nodes
