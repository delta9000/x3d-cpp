#ifndef X3D_RUNTIME_HANIM_FIELD_CONSTRAINTS_HPP
#define X3D_RUNTIME_HANIM_FIELD_CONSTRAINTS_HPP

#include "x3d/core/X3Dtypes.hpp"

#include <algorithm>

namespace x3d::runtime::hanim {

// X3D 4.0 §26.3.3.
inline bool validJointHintLength(const core::MFFloat &values) {
  return values.empty() || values.size() == 3;
}

inline bool validCoordinateIndices(const core::MFInt32 &values) {
  return std::ranges::all_of(values, [](int index) { return index >= 0; });
}

// ISO/IEC 19774-1 §6.4, referenced by X3D §26.3.5: a row-major 3×3 tensor.
inline bool validSegmentInertiaSize(const core::MFFloat &values) {
  return values.size() == 9;
}

inline bool validJointUnitValues(const core::MFFloat &values) {
  return std::ranges::all_of(values, [](float value) { return value >= 0.0f && value <= 1.0f; });
}

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_FIELD_CONSTRAINTS_HPP
