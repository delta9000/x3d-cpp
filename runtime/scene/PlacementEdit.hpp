// PlacementEdit.hpp — which placements the last structural edit touched, so a
// consumer can update those and keep the rest.
#ifndef X3D_RUNTIME_PLACEMENT_EDIT_HPP
#define X3D_RUNTIME_PLACEMENT_EDIT_HPP

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {

/// Valid only across the exact topology revisions `before` to `after`. Nodes in
/// `retired` may be destroyed: compare them, never dereference them.
struct PlacementEdit {
  std::uint64_t before = 0, after = 0;
  /// One edited child list, one URL replacement, or a complete batch of
  /// plain Inline mounts or removals in discovery order.
  std::vector<const x3d::nodes::X3DNode *> parents;
  /// For a child list: the new children start here, and the ones before kept
  /// their order. Unset for an Inline.
  std::optional<std::size_t> firstChild;
  std::vector<const x3d::nodes::X3DNode *> retired;
  std::uint64_t generation = 0;
  std::vector<const x3d::nodes::X3DNode *> dropped{}; ///< former members of a child list
  std::vector<const x3d::nodes::X3DNode *> kept{};    ///< below `dropped`, still in the scene
  bool ticking = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PLACEMENT_EDIT_HPP
