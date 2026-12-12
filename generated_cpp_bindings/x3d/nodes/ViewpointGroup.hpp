#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DChildNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFString;
using x3d::core::SFVec3f;
using x3d::core::X3DVersion;

/**
 * @class ViewpointGroup
 * @brief ViewpointGroup can contain Viewpoint, OrthoViewpoint, GeoViewpoint and
 * other ViewpointGroup nodes for better user-navigation support with a shared
 * description on the viewpoint list.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/navigation.html#ViewpointGroup
 */
class ViewpointGroup : public virtual X3DChildNode {
public:
  ViewpointGroup() noexcept;

  ~ViewpointGroup();

  static SFVec3f getDefaultCenter();

  static SFBool getDefaultDisplayed();

  static SFBool getDefaultRetainUserOffsets();

  static SFVec3f getDefaultSize();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Navigation"; }

  static int componentLevel() { return 3; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details center specifies center point of proximity box within which
   * ViewpointGroup is usable and displayed on viewpoint list.
   */
  const SFVec3f &getCenter() const { return _center; }

  /**
   * Access: inputOutput.
   * @details center specifies center point of proximity box within which
   * ViewpointGroup is usable and displayed on viewpoint list.
   */
  void setCenter(const SFVec3f &value) { _center = value; }

  void setCenter(SFVec3f &&value) { _center = std::move(value); }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details ViewpointGroup contains Viewpoint, OrthoViewpoint, GeoViewpoint
   * and other ViewpointGroup nodes that each have containerField='children'
   * default value.
   */
  const MFNode &getChildren() const { return _children; }

  /**
   * @details Permitted X3D node types: "X3DViewpointNode", "ViewpointGroup"
   */
  static const std::vector<std::string> &acceptableChildrenNodeTypes();

  /**
   * Access: inputOutput.
   * @details ViewpointGroup contains Viewpoint, OrthoViewpoint, GeoViewpoint
   * and other ViewpointGroup nodes that each have containerField='children'
   * default value.
   */
  void setChildren(const MFNode &value);

  void setChildren(MFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Text description or navigation hint to identify this
   * ViewpointGroup.
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details Text description or navigation hint to identify this
   * ViewpointGroup.
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details displayed determines whether this ViewpointGroup is displayed in
   * the current viewpoint list.
   */
  const SFBool &getDisplayed() const { return _displayed; }

  /**
   * Access: inputOutput.
   * @details displayed determines whether this ViewpointGroup is displayed in
   * the current viewpoint list.
   */
  void setDisplayed(const SFBool &value) { _displayed = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details Retain (true) or reset to zero (false) any prior user navigation
   * offsets from defined viewpoint position, orientation.
   */
  const SFBool &getRetainUserOffsets() const { return _retainUserOffsets; }

  /**
   * Access: inputOutput.
   * @details Retain (true) or reset to zero (false) any prior user navigation
   * offsets from defined viewpoint position, orientation.
   */
  void setRetainUserOffsets(const SFBool &value) { _retainUserOffsets = value; }

  /**
   * SFVec3f; access: inputOutput. Borrows the stored value.
   * @details size of Proximity box around center location, oriented within
   * local transformation frame, within which ViewpointGroup is usable and
   * displayed on viewpoint list.
   */
  const SFVec3f &getSize() const { return _size; }

  /**
   * Access: inputOutput.
   * @details size of Proximity box around center location, oriented within
   * local transformation frame, within which ViewpointGroup is usable and
   * displayed on viewpoint list.
   */
  void setSize(const SFVec3f &value) { _size = value; }

  void setSize(SFVec3f &&value) { _size = std::move(value); }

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
  SFVec3f _center;

  MFNode _children;

  SFString _description;

  SFBool _displayed;

  SFBool _retainUserOffsets;

  SFVec3f _size;
};

} // namespace x3d::nodes
