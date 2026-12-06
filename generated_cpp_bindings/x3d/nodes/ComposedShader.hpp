#pragma once

#include "x3d/core/X3DReflection.hpp"
#include "x3d/core/X3Denums.hpp"
#include "x3d/core/X3Dtypes.hpp"
#include <algorithm>
#include <any>
#include <functional>
#include <stdexcept>

#include "x3d/nodes/X3DNode.hpp"

#include "x3d/nodes/X3DAppearanceChildNode.hpp"

#include "x3d/nodes/X3DShaderNode.hpp"

#include "x3d/nodes/X3DProgrammableShaderObject.hpp"

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::SFNode;
using x3d::core::X3DVersion;

/**
 * @class ComposedShader
 * @brief ComposedShader can contain field declarations, but no CDATA section of
 * plain-text source code, since programs are composed from child ShaderPart
 * nodes.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shaders.html#ComposedShader
 */
class ComposedShader : public virtual X3DShaderNode,
                       public virtual X3DProgrammableShaderObject {
public:
  ComposedShader() = default;

  ~ComposedShader() = default;

  static SFNode getDefaultIS() { return nullptr; }

  static SFNode getDefaultMetadata() { return nullptr; }

  static std::string getContainerFieldType() { return "xs:NMTOKEN"; }

  static std::string getDefaultContainerField() { return "shaders"; }

  static std::string componentName() { return "Shaders"; }

  static int componentLevel() { return 1; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Include a field statement for each field declaration in the
   * ComposedShader node.
   */
  const MFNode &getField() const { return _field; }

  /**
   * @details Permitted X3D node types: field
   */
  static const std::vector<std::string> &acceptableFieldNodeTypes() {
    static const std::vector<std::string> types = {"field"};
    return types;
  }

  /**
   * Access: inputOutput.
   * @details Include a field statement for each field declaration in the
   * ComposedShader node.
   */
  void setField(const MFNode &value) { _field = value; }

  void setField(MFNode &&value) { _field = std::move(value); }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFNode &getIS() const { return _IS; }

  /**
   * @details Permitted X3D node types: IS
   */
  static const std::vector<std::string> &acceptableISNodeTypes() {
    static const std::vector<std::string> types = {"IS"};
    return types;
  }

  /**
   * Access: inputOutput.
   * @details
   */
  void setIS(const SFNode &value) { _IS = value; }

  void setIS(SFNode &&value) { _IS = std::move(value); }

  /**
   * SFNode; access: inputOutput. Borrows the stored value.
   * @details Information about this node can be contained in a MetadataBoolean,
   * MetadataDouble, MetadataFloat, MetadataInteger, MetadataString or
   * MetadataSet node.
   */
  const SFNode &getMetadata() const { return _metadata; }

  /**
   * @details Permitted X3D node types: X3DMetadataObject
   */
  static const std::vector<std::string> &acceptableMetadataNodeTypes() {
    static const std::vector<std::string> types = {"X3DMetadataObject"};
    return types;
  }

  /**
   * Access: inputOutput.
   * @details Information about this node can be contained in a MetadataBoolean,
   * MetadataDouble, MetadataFloat, MetadataInteger, MetadataString or
   * MetadataSet node.
   */
  void setMetadata(const SFNode &value) { _metadata = value; }

  void setMetadata(SFNode &&value) { _metadata = std::move(value); }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details ComposedShader can contain multiple ShaderPart nodes in the parts
   * field.
   */
  const MFNode &getParts() const { return _parts; }

  /**
   * @details Permitted X3D node types: ShaderPart
   */
  static const std::vector<std::string> &acceptablePartsNodeTypes() {
    static const std::vector<std::string> types = {"ShaderPart"};
    return types;
  }

  /**
   * Access: inputOutput.
   * @details ComposedShader can contain multiple ShaderPart nodes in the parts
   * field.
   */
  void setParts(const MFNode &value) { _parts = value; }

  void setParts(MFNode &&value) { _parts = std::move(value); }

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
  MFNode _field{};

  SFNode _IS{nullptr};

  SFNode _metadata{nullptr};

  MFNode _parts{};
};

} // namespace x3d::nodes
