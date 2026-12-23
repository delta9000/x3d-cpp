// PrimitiveBoxes.hpp — boxes over the points, segments or splats of one
// geometry node, which come in any order. namespace x3d::runtime.
#ifndef X3D_RUNTIME_PRIMITIVE_BOXES_HPP
#define X3D_RUNTIME_PRIMITIVE_BOXES_HPP

#include "Aabb.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace x3d::runtime {

/**
 * @brief A hierarchy of boxes over primitives, sorted along a Morton curve.
 * @details PickMesh keeps the triangles of a tessellator in their own order,
 *          which already puts neighbours together. A scanned cloud or a splat
 *          capture has no such order, so this one sorts.
 */
class PrimitiveBoxes {
public:
  /// `boxes` has one box per primitive. One with an empty box is never visited.
  explicit PrimitiveBoxes(const std::vector<Aabb> &boxes);

  /**
   * @brief Visit the primitives that can hold the closest hit.
   * @param enter The least distance a hit in a box can have, or nullopt for a
   *              box to skip.
   * @param test  Tests primitive i and returns the distance of the closest hit
   *              so far. No box beyond it is opened.
   */
  template <class Enter, class Test>
  void visit(double limit, const Enter &enter, const Test &test) const {
    if (levels_.empty()) return;
    for (const Aabb &box : levels_.back())
      if (const auto entry = enter(box); entry && *entry <= limit)
        descend(levels_.size() - 1, static_cast<std::size_t>(&box - levels_.back().data()), limit, enter, test);
  }

private:
  static constexpr std::size_t kRun = 8; // primitives under one box of the lowest level
  static constexpr std::size_t kFan = 4; // boxes under one box of the next level

  template <class Enter, class Test>
  void descend(std::size_t level, std::size_t i, double &limit, const Enter &enter,
               const Test &test) const {
    if (!level) {
      const std::size_t last = std::min((i + 1) * kRun, order_.size());
      for (std::size_t k = i * kRun; k < last; ++k) limit = test(order_[k]);
      return;
    }
    // The nearest box first: what it holds can rule out the others.
    std::array<std::pair<double, std::size_t>, kFan> near;
    std::size_t count = 0;
    const auto &below = levels_[level - 1];
    for (std::size_t k = i * kFan; k < std::min((i + 1) * kFan, below.size()); ++k)
      if (const auto entry = enter(below[k])) near[count++] = {*entry, k};
    std::sort(near.begin(), near.begin() + static_cast<std::ptrdiff_t>(count));
    for (std::size_t k = 0; k < count; ++k)
      if (near[k].first <= limit) descend(level - 1, near[k].second, limit, enter, test);
  }

  std::vector<std::uint32_t> order_;
  std::vector<std::vector<Aabb>> levels_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PRIMITIVE_BOXES_HPP
