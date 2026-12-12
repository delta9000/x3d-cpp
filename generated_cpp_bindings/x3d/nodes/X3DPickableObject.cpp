#include "x3d/nodes/X3DPickableObject.hpp"

namespace x3d::nodes {
using namespace x3d::core;

X3DPickableObject::X3DPickableObject() noexcept
    : _pickable{getDefaultPickable()} {}

X3DPickableObject::~X3DPickableObject() = default;

SFBool X3DPickableObject::getDefaultPickable() { return true; }

} // namespace x3d::nodes
