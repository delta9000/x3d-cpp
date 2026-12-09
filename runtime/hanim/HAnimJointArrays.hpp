#ifndef X3D_RUNTIME_HANIM_JOINT_ARRAYS_HPP
#define X3D_RUNTIME_HANIM_JOINT_ARRAYS_HPP

#include "x3d/core/X3Dtypes.hpp"

#include <algorithm>

namespace x3d::runtime::hanim {

// X3D 4.0 §26.3.3.
inline bool validJointHintLength(const core::MFFloat &values) {
  return values.empty() || values.size() == 3;
}

inline bool validJointSkinIndices(const core::MFInt32 &values) {
  return std::ranges::all_of(values, [](int index) { return index >= 0; });
}

inline bool validJointUnitValues(const core::MFFloat &values) {
  return std::ranges::all_of(values, [](float value) { return value >= 0.0f && value <= 1.0f; });
}

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_JOINT_ARRAYS_HPP
