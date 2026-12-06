#pragma once

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <any>
#include <functional>
#include <stdexcept>

#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DChildNode.hpp"

#include "x3d/nodes/X3DSensorNode.hpp"

#include "x3d/nodes/X3DPointingDeviceSensorNode.hpp"

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class X3DDragSensorNode
 * @brief Base type for all drag-style pointing device sensors.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/pointingDeviceSensor.html#X3DDragSensorNode
 */
class X3DDragSensorNode : public virtual X3DPointingDeviceSensorNode {
public:
  X3DDragSensorNode() = default;

  virtual ~X3DDragSensorNode() = default;

  static SFBool getDefaultAutoOffset() { return true; }

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "PointingDeviceSensor"; }

  static int componentLevel() { return 1; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getAutoOffset() const { return _autoOffset; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setAutoOffset(const SFBool &value) { _autoOffset = value; }

  /**
   * SFVec3f; access: outputOnly. Borrows the stored value.
   * @details
   */
  const SFVec3f &getTrackPoint_changed() const { return _trackPoint_changed; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitTrackPoint_changed(const SFVec3f &value) {
    _trackPoint_changed = value;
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

private:
  SFBool _autoOffset{true};

  SFVec3f _trackPoint_changed{};
};

} // namespace x3d::nodes
