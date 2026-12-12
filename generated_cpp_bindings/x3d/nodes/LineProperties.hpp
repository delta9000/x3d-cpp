#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DAppearanceChildNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFInt32;
using x3d::core::X3DVersion;

/**
 * @class LineProperties
 * @brief LineProperties allows precise fine-grained control over the rendering
 * style of lines and edges for associated geometry inside the same Shape.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shape.html#LineProperties
 */
class LineProperties : public virtual X3DAppearanceChildNode {
public:
  LineProperties() noexcept;

  ~LineProperties();

  static SFBool getDefaultApplied();

  static SFInt32 getDefaultLinetype();

  static SFFloat getDefaultLinewidthScaleFactor();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "lineProperties"; }

  static std::string componentName() { return "Shape"; }

  static int componentLevel() { return 2; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Whether or not LineProperties are applied to associated geometry.
   */
  const SFBool &getApplied() const { return _applied; }

  /**
   * Access: inputOutput.
   * @details Whether or not LineProperties are applied to associated geometry.
   */
  void setApplied(const SFBool &value) { _applied = value; }

  /**
   * SFInt32; access: inputOutput. Borrows the stored value.
   * @details linetype selects a line pattern, with solid default if defined
   * value isn't supported.
   */
  const SFInt32 &getLinetype() const { return _linetype; }

  /**
   * Access: inputOutput.
   * @details linetype selects a line pattern, with solid default if defined
   * value isn't supported.
   */
  void setLinetype(const SFInt32 &value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setLinetype() for range validation.
   */

  void setLinetypeUnchecked(const SFInt32 &value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details linewidthScaleFactor is a scale factor multiplied by
   * browser-dependent nominal linewidth, mapped to nearest available line
   * width.
   */
  const SFFloat &getLinewidthScaleFactor() const {
    return _linewidthScaleFactor;
  }

  /**
   * Access: inputOutput.
   * @details linewidthScaleFactor is a scale factor multiplied by
   * browser-dependent nominal linewidth, mapped to nearest available line
   * width.
   */
  void setLinewidthScaleFactor(const SFFloat &value) {
    _linewidthScaleFactor = value;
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
  static void checkRangesLinetype(const SFInt32 &value,
                                  const std::string &nodeType,
                                  const std::string &defName,
                                  std::vector<RangeDiagnostic> &out);

private:
  static void validateLinetype(const SFInt32 &value);

  SFBool _applied;

  SFInt32 _linetype;

  SFFloat _linewidthScaleFactor;
};

} // namespace x3d::nodes
