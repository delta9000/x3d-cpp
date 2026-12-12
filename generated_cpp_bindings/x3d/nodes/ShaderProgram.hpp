#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DProgrammableShaderObject.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"
#include <string>
#include <vector>

namespace x3d::nodes {
using x3d::core::FieldTable;
using x3d::core::MFNode;
using x3d::core::NodeVisitor;
using x3d::core::RangeDiagnostic;
using x3d::core::SFString;
using x3d::core::X3DVersion;

/**
 * @class ShaderProgram
 * @brief ShaderProgram can contain field declarations and a CDATA section of
 * plain-text source code.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shaders.html#ShaderProgram
 */
class ShaderProgram : public virtual X3DNode,
                      public virtual X3DUrlObject,
                      public virtual X3DProgrammableShaderObject {
public:
  ShaderProgram();

  ~ShaderProgram();

  static SFString getDefaultType();

  static std::string getContainerFieldType();

  static std::string getDefaultContainerField() { return "programs"; }

  static std::string componentName() { return "Shaders"; }

  static int componentLevel() { return 1; }

  /**
   * MFNode; access: inputOutput. Borrows the stored value.
   * @details Include a field statement for each field declaration in the
   * ShaderProgram node.
   */
  const MFNode &getField() const { return _field; }

  /**
   * @details Permitted X3D node types: "field"
   */
  static const std::vector<std::string> &acceptableFieldNodeTypes();

  /**
   * Access: inputOutput.
   * @details Include a field statement for each field declaration in the
   * ShaderProgram node.
   */
  void setField(const MFNode &value);

  void setField(MFNode &&value);

  /**
   * SFString; access: inputOutput. Borrows the stored value.
   * @details Embedded scripting source code can be contained within the parent
   * node as a plain-text CDATA block, without requiring escaping of special
   * characters.
   */
  const SFString &getSourceCode() const { return _sourceCode; }

  /**
   * Access: inputOutput.
   * @details Embedded scripting source code can be contained within the parent
   * node as a plain-text CDATA block, without requiring escaping of special
   * characters.
   */
  void setSourceCode(const SFString &value);

  void setSourceCode(SFString &&value);

  /**
   * SFString; access: initializeOnly. Borrows the stored value.
   * @details type indicates whether this ShaderProgram is a vertex or fragment
   * (pixel) shader.
   */
  const SFString &getType() const { return _type; }

  /**
   * initializeOnly fields can be written at parse time, but not by runtime
   * events.
   */

  void setTypeUnchecked(const SFString &value);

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

  SFString _sourceCode;

  SFString _type;
};

} // namespace x3d::nodes
