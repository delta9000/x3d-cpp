#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DMetadataObject.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class MetadataSet
 * @brief The metadata provided by this node is contained in the metadata nodes
 * of the value field.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/core.html#MetadataSet
 */
class MetadataSet : public virtual X3DNode, public virtual X3DMetadataObject {
public:
  MetadataSet() noexcept;

  ~MetadataSet();

  static SFNode getDefaultIS();

  static SFNode getDefaultMetadata();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "value"; }

  static std::string componentName() { return "Core"; }

  static int componentLevel() { return 1; }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getIS() const { return _IS; }

  /**
   * @details Permitted X3D node types: "IS"
   */
  static const std::vector<std::string> &acceptableISNodeTypes();

  /**
   * Access: inputOutput.
   * @details
   */
  void setIS(const SFNode &value);

  void setIS(SFNode &&value);

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Information about this node can be contained in a MetadataBoolean,
   * MetadataDouble, MetadataFloat, MetadataInteger, MetadataString or
   * MetadataSet node.
   */
  const SFNode &getMetadata() const { return _metadata; }

  /**
   * @details Permitted X3D node types: "X3DMetadataObject"
   */
  static const std::vector<std::string> &acceptableMetadataNodeTypes();

  /**
   * Access: inputOutput.
   * @details Information about this node can be contained in a MetadataBoolean,
   * MetadataDouble, MetadataFloat, MetadataInteger, MetadataString or
   * MetadataSet node.
   */
  void setMetadata(const SFNode &value);

  void setMetadata(SFNode &&value);

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details The value field provides a list of X3DMetadataObject nodes whose
   * meaning is each determined by their respective name field.
   */
  const MFNode &getValue() const { return _value; }

  /**
   * @details Permitted X3D node types: "X3DMetadataObject"
   */
  static const std::vector<std::string> &acceptableValueNodeTypes();

  /**
   * Access: inputOutput.
   * @details The value field provides a list of X3DMetadataObject nodes whose
   * meaning is each determined by their respective name field.
   */
  void setValue(const MFNode &value);

  void setValue(MFNode &&value);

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
  SFNode _IS;

  SFNode _metadata;

  MFNode _value;
};

} // namespace x3d::nodes
