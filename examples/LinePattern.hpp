#pragma once

#include <array>
#include <span>

namespace x3d::examples {

// §12.4.4 Table 12.3 linetypes 2-5 (dashed, dotted, dashed-dotted and
// dash-dot-dot) as lengths drawn and left out in turn, in units of the line
// width (pixels at width 1). Empty for 1, solid, which also stands in for a
// linetype the browser does not support.
inline std::span<const float> linePattern(int linetype) {
  static constexpr std::array<float, 2> kDashed{8, 4};
  static constexpr std::array<float, 2> kDotted{2, 3};
  static constexpr std::array<float, 4> kDashDot{8, 3, 2, 3};
  static constexpr std::array<float, 6> kDashDotDot{8, 3, 2, 3, 2, 3};
  switch (linetype) {
  case 2: return kDashed;
  case 3: return kDotted;
  case 4: return kDashDot;
  case 5: return kDashDotDot;
  default: return {};
  }
}

} // namespace x3d::examples
