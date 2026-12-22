// Batched frustum tests over the live placements' bounds.
#ifndef X3D_RUNTIME_EXTRACT_PLACEMENT_VISIBILITY_HPP
#define X3D_RUNTIME_EXTRACT_PLACEMENT_VISIBILITY_HPP

#include "SceneExtractor.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime::extract {

struct Frustum;

/// World bounds by RenderItemId, built by the first query and then refreshed
/// only for the placements that deltas invalidate.
class PlacementVisibility {
public:
  /// Drop everything, for a snapshot that hands out new ids.
  void reset() { cache_.reset(); }

  /// Mark what `delta` changed. Queries can skip any number of deltas,
  /// including remove and add of the same id. `hasShader(id)` says whether a
  /// placement has a shader program.
  template <class HasShader>
  void invalidate(const RenderDelta &delta, HasShader hasShader) {
    if (!cache_) return;
    for (const auto *ids : {&delta.removed, &delta.added, &delta.updatedTransform,
                            &delta.updatedGeometry, &delta.updatedSkinPose})
      for (auto id : *ids) cache_->invalidate(id);
    // Ordinary triangle bounds are independent of material colours and textures.
    for (auto id : delta.updatedMaterial)
      if (cache_->special.contains(id) || hasShader(id)) cache_->invalidate(id);
  }

  /// SceneExtractor::visiblePlacements() over the placements in `live`.
  /// `posesDelivered`: a delta() has consumed the current tick, so skin
  /// changes have reached invalidate().
  void query(const SceneExtractor &extractor, const std::unordered_set<RenderItemId> &live,
             bool posesDelivered, std::span<const ViewVolume> views,
             std::span<std::uint16_t> masks);

private:
  // Weak owners distinguish address reuse without retaining retired vertex
  // buffers across extractions.
  struct Mesh {
    std::weak_ptr<const MeshData> owner;
    Aabb local;
    double radius = 0;
    std::size_t users = 0;
  };
  // Bind-pose boxes of one skinned mesh, so visibility can bound a pose
  // without skinning every vertex.
  struct SkinBounds {
    std::weak_ptr<const hanim::SkinBinding> binding;
    std::weak_ptr<const MeshData> mesh;
    std::vector<Aabb> joints; // the source vertices each joint influences
    Aabb unweighted;          // source vertices no joint moves
    Aabb unskinned;           // corners that keep the mesh position
    std::vector<Aabb> displacements; // per binding displacer, over its offsets
    bool usable = false;
  };
  struct Placement {
    Aabb world;
    double pixels = 0;
    std::optional<double> splatRadius;
  };
  struct Block {
    static constexpr unsigned size = 16;
    using Axis = std::array<double, size>;
    std::array<Axis, 3> low{}, high{}, extent{};
    std::array<const MeshData *, size> meshes{};
    // Keep ordinary bounds contiguous for animated placements. Compare
    // ownership as well as address in case a retired mesh was replaced.
    std::array<std::weak_ptr<const MeshData>, size> owners{};
    std::array<Aabb, size> local{};
    unsigned active = 0, dirty = 0;
    Aabb bounds;
    void refit();
    void query(const Frustum &frustum, unsigned bit, std::uint16_t *masks) const;
  };
  struct Cache {
    std::unordered_map<const MeshData *, Mesh> meshes;
    std::vector<Block> blocks;
    std::unordered_map<RenderItemId, Placement> special;
    std::unordered_set<RenderItemId> particles, skins;
    std::unordered_map<RenderItemId, SkinBounds> skinBounds;
    std::vector<std::size_t> dirtyBlocks;
    void invalidate(RenderItemId id);
    std::uint64_t generation = 0;
  };

  void refresh(const SceneExtractor &extractor, const std::unordered_set<RenderItemId> &live,
               bool posesDelivered);
  Placement placementOf(const SceneExtractor &extractor, RenderItemId id, const RenderItem &item);
  // A local box holding every position deformedMesh() can produce for the
  // current pose; nullopt when only skinning the mesh can bound it.
  std::optional<Aabb> posedBounds(RenderItemId id, const RenderItem &item,
                                  const geo::GeoProjection &projection);

  std::optional<Cache> cache_;
};

} // namespace x3d::runtime::extract

#endif
