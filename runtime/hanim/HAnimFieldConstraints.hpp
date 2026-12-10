#ifndef X3D_RUNTIME_HANIM_FIELD_CONSTRAINTS_HPP
#define X3D_RUNTIME_HANIM_FIELD_CONSTRAINTS_HPP

#include "x3d/core/X3Dtypes.hpp"

#include <algorithm>
#include <cmath>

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

// X3D 4.0 §26.3.2 and §26.3.4. The generated 4.1 fields also accept LOA 5.
inline constexpr core::SFInt32 maxLoa40 = 4;

// ISO/IEC 19774-1 §6.2. Empty arrays supply the field's bind default.
inline bool validJointBindingCount(std::size_t count, std::size_t joints) {
  return count <= 1 || count == joints;
}

inline bool validJointBindingScales(const core::MFVec3f &scales) {
  return std::ranges::all_of(scales, [](const core::SFVec3f &scale) {
    const auto positive = [](float value) { return std::isfinite(value) && value > 0; };
    return positive(scale.x) && positive(scale.y) && positive(scale.z);
  });
}

} // namespace x3d::runtime::hanim

#endif // X3D_RUNTIME_HANIM_FIELD_CONSTRAINTS_HPP
