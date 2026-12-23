#pragma once

#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DSensorNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::MFString;
using x3d::core::NodeVisitor;
using x3d::core::PickSensorMatchCriterionChoices;
using x3d::core::SFNode;
using x3d::core::SFString;
using x3d::core::SharedField;
using x3d::core::X3DVersion;

/**
 * @class X3DPickSensorNode
 * @brief The X3DPickSensorNode abstract node type is the base node type that
 * represents the lowest common denominator of picking capabilities.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/picking.html#X3DPickSensorNode
 */
class X3DPickSensorNode : public virtual X3DSensorNode {
public:
  X3DPickSensorNode();

  virtual ~X3DPickSensorNode();

  static SFString getDefaultIntersectionType();

  static PickSensorMatchCriterionChoices getDefaultMatchCriterion();

  static MFString getDefaultObjectType();

  static SFNode getDefaultPickingGeometry();

  static SFString getDefaultSortOrder();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Picking"; }

  static int componentLevel() { return 1; }

  /**
   * SFString; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFString &getIntersectionType() const { return _intersectionType; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setIntersectionTypeUnchecked(const SFString &value);

  /**
   * PickSensorMatchCriterionChoices; access: inputOutput. Borrows the stored
   * value.
   * @details
   */
  const PickSensorMatchCriterionChoices &getMatchCriterion() const {
    return _matchCriterion;
  }

  /**
   * Access: inputOutput.
   * @details
   */
  void setMatchCriterion(const PickSensorMatchCriterionChoices &value) {
    _matchCriterion = value;
  }

  /**
   * MFString; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFString &getObjectType() const { return _objectType.get(); }

  /**
   * Access: inputOutput.
   * @details
   */
  void setObjectType(const MFString &value);

  void setObjectType(MFString &&value);

  /**
   * Take the value of `source` without copying it. The nodes store it once
   * until either writes the field.
   */
  void shareObjectType(const X3DPickSensorNode &source) {
    _objectType = source._objectType;
  }

  /**
   * MFNode; access: outputOnly. Borrows the stored value.
   * @details
   */
  const MFNode &getPickedGeometry() const { return _pickedGeometry; }

  /**
   * Access: outputOnly. Runtime output write path.
   * @details
   */
  void emitPickedGeometry(const MFNode &value);

  /**
   * @details Permitted X3D node types: "X3DChildNode"
   */
  static const std::vector<std::string> &acceptablePickedGeometryNodeTypes();

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getPickingGeometry() const { return _pickingGeometry; }

  /**
   * @details Permitted X3D node types: "X3DGeometryNode"
   */
  static const std::vector<std::string> &acceptablePickingGeometryNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setPickingGeometry(const SFNode &value);

  void setPickingGeometry(SFNode &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const MFNode &getPickTarget() const { return _pickTarget; }

  /**
   * @details Permitted X3D node types: "X3DGroupingNode", "X3DShapeNode",
   * "Inline"
   */
  static const std::vector<std::string> &acceptablePickTargetNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setPickTarget(const MFNode &value);

  void setPickTarget(MFNode &&value);

  /**
   * SFString; access: initializeOnly. Borrows the stored value.
   * @details
   */
  const SFString &getSortOrder() const { return _sortOrder; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setSortOrderUnchecked(const SFString &value);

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
  SFString _intersectionType;

  PickSensorMatchCriterionChoices _matchCriterion{
      PickSensorMatchCriterionChoices::MATCH_ANY};

  SharedField<MFString> _objectType;

  MFNode _pickedGeometry;

  SFNode _pickingGeometry;

  MFNode _pickTarget;

  SFString _sortOrder;
};

} // namespace x3d::nodes
