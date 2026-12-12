#pragma once

#include "x3d/core/X3Dtypes.hpp"
#include <string>

namespace x3d::nodes {
using x3d::core::SFBool;

/**
 * @class X3DPickableObject
 * @brief The X3DPickableObject abstract interface marks a node as being capable
 * of having customized picking performed on its contents or children.
 * @details
 * https://www.web3d.org/specifications/X3Dv4Draft/ISO-IEC19775-1v4.1-CD/Part01/components/picking.html#X3DPickableObject
 */
class X3DPickableObject {
public:
  X3DPickableObject() noexcept;

  virtual ~X3DPickableObject();

  static SFBool getDefaultPickable();

  /// Missing containerField defaults to "children".
  static std::string getDefaultContainerField() { return "children"; }

  static std::string componentName() { return "Picking"; }

  static int componentLevel() { return 1; }

  /**
   * SFBool; access: inputOutput. Borrows the stored value.
   * @details
   */
  const SFBool &getPickable() const { return _pickable; }

  /**
   * Access: inputOutput.
   * @details
   */
  void setPickable(const SFBool &value) { _pickable = value; }

private:
  SFBool _pickable;
};

} // namespace x3d::nodes
