#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DTangentNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFVec4f;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Tangent
 * @brief Tangent defines a set of 3D surface-normal vectors that apply either
 * to a sibling Coordinate|CoordinateDouble node, or else to a parent
 * ElevationGrid node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#Tangent
 */
class Tangent : public virtual X3DTangentNode {
public:
  Tangent() noexcept;

  ~Tangent();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "tangent"; }

  static std::string componentName() { return "Rendering"; }

  static int componentLevel() { return 5; }

  /**
   * MFVec4f; access: inputOutput. Borrows the stored value.
   * @details set of x-y-z-w orthogonal vector values for a surface, applied
   * either per-vertex or per-face to a mesh.
   */
  const MFVec4f &getVector() const { return _vector.get(); }

  /**
   * Access: inputOutput.
   * @details set of x-y-z-w orthogonal vector values for a surface, applied
   * either per-vertex or per-face to a mesh.
   */
  void setVector(const MFVec4f &value);

  void setVector(MFVec4f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setVector() for range validation.
   */

  void setVectorUnchecked(const MFVec4f &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareVector(const Tangent &source) { _vector = source._vector; }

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
  static void checkRangesVector(const MFVec4f &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

private:
  static void validateVector(const MFVec4f &value);

  SharedField<MFVec4f> _vector;
};

} // namespace x3d::nodes
