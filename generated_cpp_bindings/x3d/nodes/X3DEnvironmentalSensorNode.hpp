#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSensorNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class X3DEnvironmentalSensorNode
 * @brief Base type for the environmental sensor nodes ProximitySensor,
 * TransformSensor and VisibilitySensor.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/environmentalSensor.html#X3DEnvironmentalSensorNode
 */
class X3DEnvironmentalSensorNode : public virtual X3DSensorNode {
public:
  X3DEnvironmentalSensorNode() noexcept;

  virtual ~X3DEnvironmentalSensorNode();

  static SFVec3f getDefaultSize();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "EnvironmentalSensor"; }

  static int componentLevel() { return 1; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFVec3f &getSize() const { return _size; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setSize(const SFVec3f &value);

  void setSize(SFVec3f &&value);

  /**
   * Preserves out-of-range authored values during reader ingest.
   * Programmatic callers use setSize() for range validation.
   */

  void setSizeUnchecked(const SFVec3f &value);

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
  static void checkRangesSize(const SFVec3f &value, const std::string &nodeType,
                              const std::string &defName,
                              std::vector<RangeDiagnostic> &out);

private:
  static void validateSize(const SFVec3f &value);

  SFVec3f _size;
};

} // namespace x3d::nodes
