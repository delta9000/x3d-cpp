// BoxTree.hpp — a bounding-volume tree over a numbered list of world boxes.
// PickSystem keeps one box per placement in it, so a ray visits the placements
// near it and not the whole scene. namespace x3d::runtime.
#ifndef X3D_RUNTIME_BOX_TREE_HPP
#define X3D_RUNTIME_BOX_TREE_HPP

#include "Aabb.hpp"
#include "Ray.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace x3d::runtime {

/// Lines and points have no surface: a ray hits one that passes within a radius
/// that grows with the distance, as a pointer's pixels do.
struct RayReach {
  double base = 0;        ///< Radius at the ray's origin.
  double perDistance = 0; ///< What each unit of distance adds.
  double at(double distance) const { return base + perDistance * distance; }
  RayReach scaled(double by) const { return {base * by, perDistance * by}; }
};

/**
 * @brief Boxes 0..size()-1 and a tree over those that stay put.
 * @details A box that set() changes leaves the tree and is tested on its own,
 *          so what moves never loosens the nodes around what does not. Call
 *          update() before each query. An empty box is never found.
 */
class BoxTree {
public:
  void reset(std::vector<Aabb> boxes);
  std::size_t size() const { return boxes_.size(); }
  const Aabb &box(std::size_t i) const { return boxes_[i]; }
  void set(std::size_t i, const Aabb &box);

  /// Build the tree again, over every box, once testing the changed ones on
  /// their own has cost about as much. A query then costs O(log size) for the
  /// boxes at rest and O(1), amortized, for each that keeps moving.
  void update();

  /// The numbers, ascending, of the boxes that touch `region`.
  std::vector<std::uint32_t> touching(const Aabb &region) const;

  /**
   * @brief The boxes a ray meets, nearest entry first.
   * @details Finds what a rayAabb() test of every box finds, sorted by entry
   *          distance and then by number. With a reach, each box is first
   *          grown by the reach at its farthest corner.
   */
  class RayQuery {
  public:
    struct Found {
      float entry;       ///< Distance to the box, 0 with the origin inside it.
      std::uint32_t box; ///< Its number.
    };

    RayQuery(const BoxTree &tree, const Ray &ray, const RayReach &reach = {});

    /// Report a box that is not in the tree as number `number`, if the ray meets it.
    bool add(const Aabb &box, std::uint32_t number);

    /// The next box, or nullopt when none is left.
    std::optional<Found> next();
    /// The same box, left for next().
    std::optional<Found> peek();

  private:
    struct Pending {
      float entry;
      bool node;
      std::uint32_t index;
    };
    static bool later(const Pending &a, const Pending &b);
    void push(const Pending &pending);
    void pop();
    void addNode(std::uint32_t index);
    Aabb reached(const SFVec3f &min, const SFVec3f &max) const;

    const BoxTree &tree_;
    Ray ray_;
    float length_;
    bool finite_;
    RayReach reach_;
    bool reaching_;
    std::vector<Pending> heap_;
  };

private:
  // Children follow in preorder: the left at this index + 1, the right at
  // `next`. A leaf (count > 0) holds items_[next, next + count). A node over
  // empty boxes only has min > max.
  struct Node {
    SFVec3f min, max;
    std::uint32_t next = 0, count = 0;
  };

  void build(std::uint32_t first, std::uint32_t last);

  std::vector<Aabb> boxes_;
  std::vector<std::uint32_t> items_;
  std::vector<Node> nodes_;
  std::vector<std::uint32_t> loose_; // changed since the build
  std::vector<char> isLoose_;        // by box number
  std::size_t looseTests_ = 0;       // queries since the build times loose boxes
  bool built_ = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_BOX_TREE_HPP
