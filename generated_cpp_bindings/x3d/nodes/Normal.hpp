#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNormalNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFVec3f;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class Normal
 * @brief Normal defines a set of 3D surface-normal vectors that apply either to
 * a sibling Coordinate | CoordinateDouble node, or else to a parent
 * ElevationGrid node.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#Normal
 */
class Normal : public virtual X3DNormalNode {
public:
  Normal() noexcept;

  ~Normal();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "normal"; }

  static std::string componentName() { return "Rendering"; }

  static int componentLevel() { return 2; }

  /**
   * MFVec3f; access: inputOutput. Borrows the stored value.
   * @details set of unit-length normal vectors, corresponding to indexed
   * polygons or vertices.
   */
  const MFVec3f &getVector() const { return _vector.get(); }

  /**
   * Access: inputOutput.
   * @details set of unit-length normal vectors, corresponding to indexed
   * polygons or vertices.
   */
  void setVector(const MFVec3f &value);

  void setVector(MFVec3f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setVector() for range validation.
   */

  void setVectorUnchecked(const MFVec3f &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareVector(const Normal &source) { _vector = source._vector; }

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
  static void checkRangesVector(const MFVec3f &value,
                                const std::string &nodeType,
                                const std::string &defName,
                                std::vector<RangeDiagnostic> &out);

private:
  static void validateVector(const MFVec3f &value);

  SharedField<MFVec3f> _vector;
};

} // namespace x3d::nodes
