#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class X3DRigidJointNode
 * @brief The X3DRigidJointNode abstract node type is the base type for all
 * joint types.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/rigidBodyPhysics.html#X3DRigidJointNode
 */
class X3DRigidJointNode : public virtual X3DNode {
public:
  X3DRigidJointNode();

  virtual ~X3DRigidJointNode();

  static SFNode getDefaultBody1();

  static SFNode getDefaultBody2();

  static MFString getDefaultForceOutput();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "RigidBodyPhysics"; }

  static int componentLevel() { return 2; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getBody1() const { return _body1; }

  /**
   * @details Permitted X3D node types: "RigidBody"
   */
  static const std::vector<std::string> &acceptableBody1NodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setBody1(const SFNode &value);

  void setBody1(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getBody2() const { return _body2; }

  /**
   * @details Permitted X3D node types: "RigidBody"
   */
  static const std::vector<std::string> &acceptableBody2NodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setBody2(const SFNode &value);

  void setBody2(SFNode &&value);

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFString &getForceOutput() const { return _forceOutput.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setForceOutput(const MFString &value);

  void setForceOutput(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareForceOutput(const X3DRigidJointNode &source) {
    _forceOutput = source._forceOutput;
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
  SFNode _body1;

  SFNode _body2;

  SharedField<MFString> _forceOutput;
};

} // namespace x3d::nodes
