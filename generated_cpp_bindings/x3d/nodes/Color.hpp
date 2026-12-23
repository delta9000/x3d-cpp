#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DColorNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFColor;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Color
 * @brief Color node defines a set of RGB color values that apply either to a
 * sibling Coordinate|CoordinateDouble node, or else to a parent ElevationGrid
 * node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#Color
 */
class Color : public virtual X3DColorNode {
public:
  Color() noexcept;

  ~Color();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "color"; }

  static std::string componentName() { return "Rendering"; }

  static int componentLevel() { return 1; }

  /**
   * MFColor; access: inputOutput. Borrows the stored value.
   * @details The color field defines an array of 3-tuple RGB colors.
   */
  const MFColor &getColor() const { return _color.get(); }

  /**
   * Access: inputOutput.
   * @details The color field defines an array of 3-tuple RGB colors.
   */
  void setColor(const MFColor &value);

  void setColor(MFColor &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setColor() for range validation.
   */

  void setColorUnchecked(const MFColor &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareColor(const Color &source) { _color = source._color; }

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
  static void checkRangesColor(const MFColor &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  static void validateColor(const MFColor &value);

  SharedField<MFColor> _color;
};

} // namespace x3d::nodes
