#include "PrimitiveBoxes.hpp"

namespace x3d::runtime {

namespace {

// 21 bits to every third bit.
std::uint64_t spreadBits(std::uint64_t x) {
  x = (x | x << 32) & 0x001f00000000ffffull;
  x = (x | x << 16) & 0x001f0000ff0000ffull;
  x = (x | x << 8) & 0x100f00f00f00f00full;
  x = (x | x << 4) & 0x10c30c30c30c30c3ull;
  return (x | x << 2) & 0x1249249249249249ull;
}

// 21 bits an axis: a stray point a thousand times farther out than the rest
// still leaves them two thousand cells.
std::uint64_t cell(double x, double lo, double hi) {
  return hi > lo ? spreadBits(static_cast<std::uint64_t>((x - lo) / (hi - lo) * 0x1fffff)) : 0;
}

} // namespace

PrimitiveBoxes::PrimitiveBoxes(const std::vector<Aabb> &boxes) {
  Aabb all;
  for (const Aabb &box : boxes) all.unionWith(box);
  if (all.empty) return;
  std::vector<std::pair<std::uint64_t, std::uint32_t>> keys;
  keys.reserve(boxes.size());
  for (std::size_t i = 0; i < boxes.size(); ++i) {
    const Aabb &b = boxes[i];
    if (b.empty) continue;
    const auto code = [&](float SFVec3f::*axis) {
      return cell(0.5 * (double{b.min.*axis} + b.max.*axis), all.min.*axis, all.max.*axis);
    };
    keys.emplace_back(code(&SFVec3f::x) | code(&SFVec3f::y) << 1 | code(&SFVec3f::z) << 2,
                      static_cast<std::uint32_t>(i));
  }
  std::sort(keys.begin(), keys.end());
  order_.reserve(keys.size());
  auto &runs = levels_.emplace_back((keys.size() + kRun - 1) / kRun);
  for (const auto &[key, i] : keys) {
    runs[order_.size() / kRun].unionWith(boxes[i]);
    order_.push_back(i);
  }
  while (levels_.back().size() > kFan) {
    std::vector<Aabb> above((levels_.back().size() + kFan - 1) / kFan);
    for (std::size_t i = 0; i < levels_.back().size(); ++i) above[i / kFan].unionWith(levels_.back()[i]);
    levels_.push_back(std::move(above));
  }
}

} // namespace x3d::runtime
