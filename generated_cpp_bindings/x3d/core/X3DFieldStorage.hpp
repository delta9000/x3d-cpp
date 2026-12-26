#pragma once

#include "x3d/core/X3Dtypes.hpp"

// Separate X3D interfaces can declare the same field. Inherit its storage
// virtually so even a node implementing several interfaces owns one value.
namespace x3d::core::field_storage {

class DescriptionStorage {
protected:
  SFString _description{};
};

class IsActiveStorage {
protected:
  SFBool _isActive{};
};

} // namespace x3d::core::field_storage
