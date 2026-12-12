#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include <string>
#include <utility>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::NodeVisitor;
using x3d::core::SFBool;
using x3d::core::SFFloat;
using x3d::core::SFNode;
using x3d::core::SFRotation;
using x3d::core::SFString;
using x3d::core::X3DVersion;

/**
 * @class X3DViewpointNode
 * @brief Node type X3DViewpointNode defines a specific location in the local
 * coordinate system from which the user may view the scene, and also defines a
 * viewpoint binding stack.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/navigation.html#X3DViewpointNode
 */
class X3DViewpointNode : public virtual X3DBindableNode {
public:
  X3DViewpointNode() noexcept;

  virtual ~X3DViewpointNode();

  static SFFloat getDefaultFarDistance();

  static SFBool getDefaultJump();

  static SFNode getDefaultNavigationInfo();

  static SFFloat getDefaultNearDistance();

  static SFRotation getDefaultOrientation();

  static SFBool getDefaultRetainUserOffsets();

  static SFBool getDefaultViewAll();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Navigation"; }

  static int componentLevel() { return 1; }

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFString &getDescription() const { return _description; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setDescription(const SFString &value);

  void setDescription(SFString &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getFarDistance() const { return _farDistance; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setFarDistance(const SFFloat &value) { _farDistance = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getJump() const { return _jump; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setJump(const SFBool &value) { _jump = value; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getNavigationInfo() const { return _navigationInfo; }

  /**
   * @details Permitted X3D node types: "NavigationInfo"
   */
  static const std::vector<std::string> &acceptableNavigationInfoNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setNavigationInfo(const SFNode &value);

  void setNavigationInfo(SFNode &&value);

  /**
   * SFFloat; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFFloat &getNearDistance() const { return _nearDistance; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setNearDistance(const SFFloat &value) { _nearDistance = value; }

  /**
   * SFRotation; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFRotation &getOrientation() const { return _orientation; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setOrientation(const SFRotation &value) { _orientation = value; }

  void setOrientation(SFRotation &&value) { _orientation = std::move(value); }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getRetainUserOffsets() const { return _retainUserOffsets; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setRetainUserOffsets(const SFBool &value) { _retainUserOffsets = value; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getViewAll() const { return _viewAll; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setViewAll(const SFBool &value) { _viewAll = value; }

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
  SFString _description;

  SFFloat _farDistance;

  SFBool _jump;

  SFNode _navigationInfo;

  SFFloat _nearDistance;

  SFRotation _orientation;

  SFBool _retainUserOffsets;

  SFBool _viewAll;
};

} // namespace x3d::nodes
