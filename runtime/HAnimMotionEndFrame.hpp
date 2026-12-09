#ifndef X3D_RUNTIME_HANIM_MOTION_END_FRAME_HPP
#define X3D_RUNTIME_HANIM_MOTION_END_FRAME_HPP

#include "x3d/nodes/HAnimMotion.hpp"

#include <optional>
#include <string_view>

namespace x3d::runtime::hanim {

// An explicit zero sets a playback boundary. An omitted endFrame follows the
// frame count and must stay omitted across copies and encoding round trips.
inline std::optional<bool> explicitMotionEndFrame(const nodes::X3DNode &node,
                                                  std::string_view field) {
  if (field == "endFrame")
    if (const auto *motion = dynamic_cast<const nodes::HAnimMotion *>(&node))
      return motion->hasExplicitEndFrame();
  return std::nullopt;
}

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_MOTION_END_FRAME_HPP
