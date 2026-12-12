#pragma once

#include <string>

namespace x3d::nodes {

/**
 * @class X3DField
 * @brief X3DField is the abstract field type from which all single values field
 * types are derived. All fields directly derived from X3DField have names
 * beginning with SF (single-valued field). SF fields may only contain a single
 * value of the type indicated by the name of the field type.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/fieldTypes.html#X3DField
 */
class X3DField {
public:
  X3DField() noexcept;

  virtual ~X3DField();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

private:
};

} // namespace x3d::nodes
