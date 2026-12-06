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
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::X3DVersion;

/**
 * @class Cylinder
 * @brief Cylinder is a geometry node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/geometry3D.html#Cylinder
 */
class Cylinder : public virtual X3DGeometryNode {
public:
  Cylinder() = default;

  ~Cylinder() = default;

  static SFBool getDefaultBottom() { return true; }

  static SFFloat getDefaultHeight() { return 2; }

  static SFFloat getDefaultRadius() { return 1; }

  static SFBool getDefaultSide() { return true; }

  static SFBool getDefaultSolid() { return true; }

  static SFBool getDefaultTop() { return true; }

  static std::string getContainerFieldType() { return "xs:NMTOKEN"; }

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Geometry3D"; }

  static int componentLevel() { return 1; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether to draw bottom (inside faces are never drawn).
   */
  const SFBool &getBottom() const { return _bottom; }

  /**
   * Access: inputOutput.
   * @details Whether to draw bottom (inside faces are never drawn).
   */
  void setBottom(const SFBool &value) { _bottom = value; }

  /**
   * SFFloat; access: initializeOnly. Borrows the stored value.
   * @details Size in meters.
   */
  const SFFloat &getHeight() const { return _height; }
  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */
  void setHeightUnchecked(const SFFloat &value) { _height = value; }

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
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether to draw sides (inside faces are never drawn).
   */
  const SFBool &getSide() const { return _side; }

  /**
   * Access: inputOutput.
   * @details Whether to draw sides (inside faces are never drawn).
   */
  void setSide(const SFBool &value) { _side = value; }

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
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether to draw top (inside faces are never drawn).
   */
  const SFBool &getTop() const { return _top; }

  /**
   * Access: inputOutput.
   * @details Whether to draw top (inside faces are never drawn).
   */
  void setTop(const SFBool &value) { _top = value; }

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
  static void checkRangesHeight(const SFFloat &value,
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

private:
  SFBool _bottom{true};

  SFFloat _height{2};

  SFFloat _radius{1};

  SFBool _side{true};

  SFBool _solid{true};

  SFBool _top{true};
};

} // namespace x3d::nodes
