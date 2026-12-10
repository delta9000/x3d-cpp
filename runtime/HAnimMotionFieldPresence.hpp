#ifndef X3D_RUNTIME_HANIM_MOTION_FIELD_PRESENCE_HPP
#define X3D_RUNTIME_HANIM_MOTION_FIELD_PRESENCE_HPP

#include "x3d/nodes/HAnimMotion.hpp"

#include <optional>
#include <string_view>

namespace x3d::runtime::hanim {

// Omitted endpoints and selections follow the motion's playable interval.
// Preserve that distinction from an explicit zero across copies and encodings.
inline std::optional<bool> explicitMotionField(const nodes::X3DNode &node, std::string_view field) {
  if (field == "endFrame" || field == "frameIndex")
    if (const auto *motion = dynamic_cast<const nodes::HAnimMotion *>(&node))
      return field == "endFrame" ? motion->hasExplicitEndFrame() : motion->hasExplicitFrameIndex();
  return std::nullopt;
}

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_MOTION_FIELD_PRESENCE_HPP
