// soak_memory.hpp — how the soak tools read this process's memory and decide
// that it keeps growing.
#ifndef X3D_TOOLS_SOAK_MEMORY_HPP
#define X3D_TOOLS_SOAK_MEMORY_HPP

#include <malloc.h>

#include <algorithm>
#include <cstddef>
#include <vector>

namespace x3d::soak {

/// Bytes the program has allocated and not freed.
inline long heapBytes() {
  const auto info = mallinfo2();
  return long(info.uordblks + info.hblkhd);
}

/// How far the lowest sample of the last three tenths of a run lies above the
/// lowest of the three tenths before. A leak raises even the lowest samples,
/// while a table that is swept once it has doubled does not.
inline long laterGrowth(const std::vector<long> &samples) {
  const auto n = std::ptrdiff_t(samples.size());
  if (n < 2) return 0;
  const auto at = [&](std::ptrdiff_t tenths) { return samples.begin() + n * tenths / 10; };
  return *std::min_element(at(7), samples.end()) - *std::min_element(at(4), std::max(at(7), at(4) + 1));
}

/// Tables that are swept as they double, each at its own pace, move the lowest samples this much.
inline constexpr long kNoise = 128 * 1024;

} // namespace x3d::soak

#endif
