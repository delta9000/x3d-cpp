#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DProgrammableShaderObject.hpp"
#include "x3d/nodes/X3DShaderNode.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class PackagedShader
 * @brief PackagedShader can contain field declarations, but no CDATA section of
 * plain-text source code.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shaders.html#PackagedShader
 */
class PackagedShader : public virtual X3DShaderNode,
                       public virtual X3DUrlObject,
                       public virtual X3DProgrammableShaderObject {
public:
  PackagedShader() noexcept;

  ~PackagedShader();

  static SFNode getDefaultIS();

  static SFNode getDefaultMetadata();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "shaders"; }

  static std::string componentName() { return "Shaders"; }

  static int componentLevel() { return 1; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Include a field statement for each field declaration in the
   * PackagedShader node.
   */
  const MFNode &getField() const { return _field; }

  /**
   * @details Permitted X3D node types: "field"
   */
  static const std::vector<std::string> &acceptableFieldNodeTypes();

  /**
   * Access: inputOutput.
   * @details Include a field statement for each field declaration in the
   * PackagedShader node.
   */
  void setField(const MFNode &value);

  void setField(MFNode &&value);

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

private:
  MFNode _field;

  SFNode _IS;

  SFNode _metadata;
};

} // namespace x3d::nodes
