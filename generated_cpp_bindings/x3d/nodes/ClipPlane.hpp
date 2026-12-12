#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFBool;
using x3d::core::SFVec4f;
using x3d::core::X3DVersion;

/**
 * @class ClipPlane
 * @brief ClipPlane specifies a single plane equation used to clip (i.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rendering.html#ClipPlane
 */
class ClipPlane : public virtual X3DChildNode {
public:
  ClipPlane() noexcept;

  ~ClipPlane();

  static SFBool getDefaultEnabled();

  static SFVec4f getDefaultPlane();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Rendering"; }

  static int componentLevel() { return 5; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Enables/disables node operation.
   */
  const SFBool &getEnabled() const { return _enabled; }

  /**
   * Access: inputOutput.
   * @details Enables/disables node operation.
   */
  void setEnabled(const SFBool &value) { _enabled = value; }

  /**
   * SFVec4f; access: inputOutput. Borrows the stored value.
   * @details If (a,b,c,d) is the plane, with the first three components being a
   * normalized vector describing the plane's normal direction (and thus the
   * fourth component d being distance from the origin), a point (x,y,z) is
   * visible to the user, with regards to the clipping plane, if a*x+b*y+c*z+d
   * is greater than 0.
   */
  const SFVec4f &getPlane() const { return _plane; }

  /**
   * Access: inputOutput.
   * @details If (a,b,c,d) is the plane, with the first three components being a
   * normalized vector describing the plane's normal direction (and thus the
   * fourth component d being distance from the origin), a point (x,y,z) is
   * visible to the user, with regards to the clipping plane, if a*x+b*y+c*z+d
   * is greater than 0.
   */
  void setPlane(const SFVec4f &value);

  void setPlane(SFVec4f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setPlane() for range validation.
   */

  void setPlaneUnchecked(const SFVec4f &value);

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
  static void checkRangesPlane(const SFVec4f &value,
                               const std::string &nodeType,
                               const std::string &defName,
                               std::vector<RangeDiagnostic> &out);

private:
  static void validatePlane(const SFVec4f &value);

  SFBool _enabled;

  SFVec4f _plane;
};

} // namespace x3d::nodes
