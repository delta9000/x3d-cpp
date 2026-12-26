// CollisionIndex.hpp — the scene's collidable placements in a tree of world
// boxes, so an avatar query tests the geometry near the avatar and not all of
// it. namespace x3d::runtime.
#ifndef X3D_RUNTIME_COLLISION_INDEX_HPP
#define X3D_RUNTIME_COLLISION_INDEX_HPP

#include "BoxTree.hpp"
#include "FontMetrics.hpp"
#include "Mat4.hpp"
#include "RecursionLimits.hpp"
#include "RenderItemRefs.hpp"
#include "X3DScene.hpp"

#include <cstddef>
#include <cstdint>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

class DirtyTracker;
class TransformSystem;
namespace geo { class GeoProjection; }

/**
 * @brief Every placement whose geometry could collide, per path.
 * @details Holds all branches: a Collision's proxy and children, and every
 *          Switch and LOD child. onCollisionPath() and the query's LOD test read the
 *          fields that choose between them, so a query sees those changes at once. Billboards are
 *          plain groups here (§23.4.2 collides them unrotated).
 */
class CollisionIndex {
public:
  struct Entry {
    extract::PathKey path; ///< Root to the node that has the geometry.
    Mat4 world;            ///< Its frame.
  };

  /// Forget the index: the graph changed in a way no log reports.
  void clear() { built_ = false; }

  /// A geometry, or a node it reads such as its Coordinate, was written.
  void geometryWritten(const x3d::nodes::X3DNode *node);

  /**
   * @brief Bring the index up to date with the scene as it stands now.
   * @param unsettled Writes that `transforms` has not propagated yet.
   * @return False when it cannot answer: the hierarchy is being edited, or the
   *         scene is larger than `maxVisits` or its paths need too much memory. The caller then walks the scene.
   */
  bool refresh(const std::vector<x3d::nodes::X3DNode *> &roots, const Scene::InlineScenes &inlines,
               const geo::GeoProjection &projection, const TransformSystem &transforms,
               std::span<const DirtyTracker *const> unsettled, std::size_t maxVisits);

  /// Box i holds everything entry(i) can collide with.
  const BoxTree &tree() const { return tree_; }
  const Entry &entry(std::size_t i) const { return entries_[i]; }

  /// Do the Collision and Switch nodes on the path let its end collide? Fills
  /// `groups` with the Collision nodes that enclose it, outermost first.
  /// `underLod` tells that the answer also depends on the level an LOD displays.
  static bool onCollisionPath(const extract::PathKey &path,
                              std::vector<x3d::nodes::X3DNode *> &groups, bool &underLod);

  static bool isLineOrPointGeometry(const std::string &type);

  /// Everything a geometry node reads its shape from: itself, its coordinates,
  /// contours, control curves, font style. `complete` is false when there are
  /// too many to list.
  static std::vector<const x3d::nodes::X3DNode *> geometrySources(
      const x3d::nodes::X3DNode &geometry, const Scene::InlineScenes &inlines, bool &complete);

  /// Does a write to this node change only the geometry that has it as a source?
  static bool changesOnlyReaders(const x3d::nodes::X3DNode *written);

  /// The glyphs that size Text.
  void setFontMetrics(extract::FontMetrics metrics, extract::FontShaper shaper);

private:
  struct Build;
  void drop();
  void enumerate(const x3d::nodes::X3DNode *node, const Mat4 &world, Build &build);
  using X3DNode = x3d::nodes::X3DNode;
  void indexSources(const x3d::nodes::X3DNode *geometry, const X3DNode &read, const Scene::InlineScenes &inlines);
  Aabb worldBox(const extract::PathKey &path, const Mat4 &world, const geo::GeoProjection &projection) const;

  extract::FontMetrics fontMetrics_;
  extract::FontShaper fontShaper_;
  std::vector<Entry> entries_;
  BoxTree tree_;
  using Range = std::pair<std::size_t, std::size_t>;
  std::unordered_map<const x3d::nodes::X3DNode *, std::vector<Range>> under_; // by transform
  std::unordered_map<const x3d::nodes::X3DNode *, std::vector<std::size_t>> placementsOf_; // by geometry
  std::unordered_map<const x3d::nodes::X3DNode *, std::vector<const x3d::nodes::X3DNode *>>
      readers_; // geometry nodes by what they read
  std::unordered_set<const x3d::nodes::X3DNode *> untracked_; // geometry that reads too many nodes
  std::vector<const x3d::nodes::X3DNode *> written_; // geometry whose boxes are out of date
  bool built_ = false;
  bool complete_ = false;
  std::size_t maxVisits_ = 0;
  std::uint64_t transformRevision_ = 0;
  std::uint64_t structureRevision_ = 0;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_COLLISION_INDEX_HPP
