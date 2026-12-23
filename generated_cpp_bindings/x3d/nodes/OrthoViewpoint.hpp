#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DViewpointNode.hpp"
#include <string>
#include <utility>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFFloat;
using x3d::core::NodeVisitor;
using x3d::core::SFVec3f;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class OrthoViewpoint
 * @brief OrthoViewpoint provides an orthographic perspective-free view of a
 * scene from a specific location and direction.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/navigation.html#OrthoViewpoint
 */
class OrthoViewpoint : public virtual X3DViewpointNode {
public:
  OrthoViewpoint();

  ~OrthoViewpoint();

  static SFVec3f getDefaultCenterOfRotation();

  static MFFloat getDefaultFieldOfView();

  static SFVec3f getDefaultPosition();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Navigation"; }

  static int componentLevel() { return 3; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details centerOfRotation specifies center point about which to rotate
   * user's eyepoint when in EXAMINE or LOOKAT mode.
   */
  const SFVec3f &getCenterOfRotation() const { return _centerOfRotation; }

  /**
   * Access: inputOutput.
   * @details centerOfRotation specifies center point about which to rotate
   * user's eyepoint when in EXAMINE or LOOKAT mode.
   */
  void setCenterOfRotation(const SFVec3f &value) { _centerOfRotation = value; }

  void setCenterOfRotation(SFVec3f &&value) {
    _centerOfRotation = std::move(value);
  }

  /**
   * MFFloat; access: inputOutput. Borrows the stored value.
   * @details Minimum and maximum extents of view in units of local coordinate
   * system.
   */
  const MFFloat &getFieldOfView() const { return _fieldOfView.get(); }

  /**
   * Access: inputOutput.
   * @details Minimum and maximum extents of view in units of local coordinate
   * system.
   */
  void setFieldOfView(const MFFloat &value);

  void setFieldOfView(MFFloat &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareFieldOfView(const OrthoViewpoint &source) {
    _fieldOfView = source._fieldOfView;
  }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details position (x, y, z in meters) relative to local coordinate system.
   */
  const SFVec3f &getPosition() const { return _position; }

  /**
   * Access: inputOutput.
   * @details position (x, y, z in meters) relative to local coordinate system.
   */
  void setPosition(const SFVec3f &value) { _position = value; }

  void setPosition(SFVec3f &&value) { _position = std::move(value); }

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
  SFVec3f _centerOfRotation;

  SharedField<MFFloat> _fieldOfView;

  SFVec3f _position;
};

} // namespace x3d::nodes
