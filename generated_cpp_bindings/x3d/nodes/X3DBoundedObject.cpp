#include "x3d/nodes/X3DBoundedObject.hpp"

namespace x3d::nodes {
using namespace x3d::core;

X3DBoundedObject::X3DBoundedObject() noexcept
    : _bboxCenter{getDefaultBboxCenter()},
      _bboxDisplay{getDefaultBboxDisplay()}, _bboxSize{getDefaultBboxSize()},
      _visible{getDefaultVisible()} {}

X3DBoundedObject::~X3DBoundedObject() = default;

SFVec3f X3DBoundedObject::getDefaultBboxCenter() { return SFVec3f{0, 0, 0}; }

SFBool X3DBoundedObject::getDefaultBboxDisplay() { return false; }

SFVec3f X3DBoundedObject::getDefaultBboxSize() { return SFVec3f{-1, -1, -1}; }

SFBool X3DBoundedObject::getDefaultVisible() { return true; }

} // namespace x3d::nodes
