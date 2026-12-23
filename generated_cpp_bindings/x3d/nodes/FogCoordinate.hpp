#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DGeometricPropertyNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class FogCoordinate
 * @brief FogCoordinate defines a set of explicit fog depths on a per-vertex
 * basis, overriding Fog visibilityRange.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/environmentalEffects.html#FogCoordinate
 */
class FogCoordinate : public virtual X3DGeometricPropertyNode {
public:
  FogCoordinate() noexcept;

  ~FogCoordinate();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "fogCoord"; }

  static std::string componentName() { return "EnvironmentalEffects"; }

  static int componentLevel() { return 4; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details depth contains a set of 3D coordinate (triplet) point values.
   */
  const MFFloat &getDepth() const { return _depth.get(); }

  /**
   * Access: inputOutput.
   * @details depth contains a set of 3D coordinate (triplet) point values.
   */
  void setDepth(const MFFloat &value);

  void setDepth(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setDepth() for range validation.
   */

  void setDepthUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareDepth(const FogCoordinate &source) { _depth = source._depth; }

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
  static void checkRangesDepth(const MFFloat &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  static void validateDepth(const MFFloat &value);

  SharedField<MFFloat> _depth;
};

} // namespace x3d::nodes
