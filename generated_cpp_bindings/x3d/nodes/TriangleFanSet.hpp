#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DComposedGeometryNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFInt32;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class TriangleFanSet
 * @brief TriangleFanSet is a geometry node containing a
 * Coordinate|CoordinateDouble node, and can also contain Color|ColorRGBA,
 * Normal and TextureCoordinate nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#TriangleFanSet
 */
class TriangleFanSet : public virtual X3DComposedGeometryNode {
public:
  TriangleFanSet() noexcept;

  ~TriangleFanSet();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "geometry"; }

  static std::string componentName() { return "Rendering"; }

  static int componentLevel() { return 3; }

  /**
   * MFInt32; access: inputOutput. Borrows the stored value.
   * @details fanCount array provides number of vertices in each fan.
   */
  const MFInt32 &getFanCount() const { return _fanCount.get(); }

  /**
   * Access: inputOutput.
   * @details fanCount array provides number of vertices in each fan.
   */
  void setFanCount(const MFInt32 &value);

  void setFanCount(MFInt32 &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setFanCount() for range validation.
   */

  void setFanCountUnchecked(const MFInt32 &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareFanCount(const TriangleFanSet &source) {
    _fanCount = source._fanCount;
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
  static void checkRangesFanCount(const MFInt32 &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

private:
  static void validateFanCount(const MFInt32 &value);

  SharedField<MFInt32> _fanCount;
};

} // namespace x3d::nodes
