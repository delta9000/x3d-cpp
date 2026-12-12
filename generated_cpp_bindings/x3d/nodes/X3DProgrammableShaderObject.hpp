#pragma once

#include <string>

namespace x3d::nodes {

/**
 * @class X3DProgrammableShaderObject
 * @brief Base type for all nodes that specify arbitrary fields for interfacing
 * with per-object attribute values.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/shaders.html#X3DProgrammableShaderObject
 */
class X3DProgrammableShaderObject {
public:
  X3DProgrammableShaderObject() noexcept;

  virtual ~X3DProgrammableShaderObject();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Shaders"; }

  static int componentLevel() { return 1; }

private:
};

} // namespace x3d::nodes
