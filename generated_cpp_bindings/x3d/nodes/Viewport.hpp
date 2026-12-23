#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DViewportNode.hpp"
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
 * @class Viewport
 * @brief Viewport is a Grouping node that can contain most nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/layering.html#Viewport
 */
class Viewport : public virtual X3DViewportNode {
public:
  Viewport();

  ~Viewport();

  static MFFloat getDefaultClipBoundary();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "viewport"; }

  static std::string componentName() { return "Layering"; }

  static int componentLevel() { return 1; }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details clipBoundary is specified in fractions of the normal render
   * surface in the sequence left/right/bottom/top.
   */
  const MFFloat &getClipBoundary() const { return _clipBoundary.get(); }

  /**
   * Access: inputOutput.
   * @details clipBoundary is specified in fractions of the normal render
   * surface in the sequence left/right/bottom/top.
   */
  void setClipBoundary(const MFFloat &value);

  void setClipBoundary(MFFloat &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setClipBoundary() for range validation.
   */

  void setClipBoundaryUnchecked(const MFFloat &value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareClipBoundary(const Viewport &source) {
    _clipBoundary = source._clipBoundary;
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
  static void checkRangesClipBoundary(const MFFloat &value,
                                      const std::string &nodeType,
                                      const std::string &defName,
                                      std::vector<RangeDiagnostic> &out);

private:
  static void validateClipBoundary(const MFFloat &value);

  SharedField<MFFloat> _clipBoundary;
};

} // namespace x3d::nodes
