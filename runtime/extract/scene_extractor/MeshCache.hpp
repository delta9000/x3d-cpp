// Meshes built from geometry nodes, shared by every placement that agrees on
// the geometry and its texture transform (ADR-0045).
#ifndef X3D_RUNTIME_EXTRACT_MESH_CACHE_HPP
#define X3D_RUNTIME_EXTRACT_MESH_CACHE_HPP

#include "GeometryContent.hpp"
#include "TextureTransform2D.hpp"
#include "MeshBudget.hpp"
#include "MeshBuilder.hpp"
#include "RenderItemRefs.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime::extract {

struct TextureCoordinateBake;

/// A raw mesh that still needs default UVs and normals smoothed at `crease`.
/// It is private to the extractor until its first publication finishes it in
/// place, so its identity for versions and texture bakes does not change.
class MeshPublication {
public:
  MeshPublication(std::shared_ptr<MeshData> pending, float crease)
    : pending_(std::move(pending)), crease_(crease) {}

  const MeshRef &published() const { return published_; }
  bool pending() const { return pending_ != nullptr; }
  const MeshRef &finish();

private:
  MeshRef published_;
  std::shared_ptr<MeshData> pending_;
  float crease_ = 0.0f;
};

/// Entries stay until clear() or evict(), so a full walk rebuilds every mesh and
/// a delta rebuilds only the geometry that changed. Geometry nodes with equal
/// content (PROTO instances, Inline copies) share one mesh, whenever each is
/// built: the first snapshot, a later arrival or a rebuild after a write.
class MeshCache {
public:
  struct Entry {
    MeshRef mesh = emptyMeshRef();
    bool recognized = false;
    bool pendingGlyphs = false;
    std::shared_ptr<MeshPublication> publication{};
    // Generated bind normals by source coordinate, or empty for a split mesh.
    std::shared_ptr<const std::vector<SFVec3f>> skinNormals{};
    // This mesh's share of maxSceneVertices, given back with its last entry.
    MeshBudget::Charge charge{};
  };

  struct BuildInputs {
    const MeshBuildOptions &options;
    const geo::GeoProjection &projection;
    /// Each NURBS surface held by a NurbsSet, and that set.
    const std::unordered_map<const X3DNode *, const X3DNode *> &nurbsSets;
    /// The file that holds a Text: equal Texts of two files can have two fonts.
    FontScope fontScope = 0;
  };

  /// The mesh inputs of an exact Box, Sphere, Cone or Cylinder, as float bits
  /// so signed zeros stay distinct; nullopt for any other type. A change of the
  /// tessellation options needs evict() for every one of them.
  using PrimitiveKey = std::array<std::uint32_t, 5>;
  static std::optional<PrimitiveKey> primitiveKey(const X3DNode &node);

  /// Fields can have been written since the last walk or delta: forget the
  /// value hashes that are keyed by field storage. Meshes are built again after
  /// one that did not fit in maxSceneVertices.
  void startPass() {
    valueHashes_.clear();
    budget_.startPass();
  }
  /// Stop offering the mesh of `geom` to equal geometry. Call it for every
  /// written or released geometry before the first build of a pass. The node's
  /// own entry stays until evict().
  void withdraw(const X3DNode *geom);

  /// The mesh of `geom` before texture transforms, built on first use. `owner`
  /// is the HAnimSegment or HAnimSite whose displacers deform it, or null; each
  /// owner gets its own mesh. `deferNormals` leaves crease smoothing to the
  /// publication. The reference is valid until evict() or clear().
  const Entry &raw(const X3DNode *geom, const X3DNode *owner, const BuildInputs &inputs,
                   bool deferNormals);
  /// `raw` with `plan` baked into its texture coordinates; `raw` for no plan.
  /// Geometries that share `raw` share the result too. `raw`
  /// itself when the copy does not fit in `maxSceneVertices`.
  MeshRef baked(const X3DNode *geom, MeshRef raw, const std::vector<TextureCoordinateBake> &plan,
                std::size_t maxSceneVertices);

  using Frames = std::vector<SFVec4f>;
  // Optional storage. The caller uses the existing derivative path if a
  // complete stream does not fit. The internal limit is injectable in tests.
  std::shared_ptr<const Frames> normalMapFrames(const MeshRef &mesh, std::size_t channel,
                                                std::size_t byteLimit = 64u << 20);

  /// Swap a raw mesh of `geom` for its published copy. Before the first
  /// publication, leave it and return the slot that will finish it.
  std::shared_ptr<MeshPublication> publish(const X3DNode *geom, MeshRef &mesh) const;
  /// One generated bind normal per source coordinate of the raw mesh of `geom`.
  /// Null when `mesh` is another mesh or its normals split a source.
  const std::vector<SFVec3f> *skinNormals(const X3DNode *geom, const MeshRef &mesh,
                                          std::size_t sources);

  void evict(const X3DNode *geom);
  void clear();

  bool contains(const X3DNode *geom) const { return raw_.count(geom) != 0; }
  template <class Visit> void forEachGeometry(Visit visit) const {
    for (const auto &entry : raw_) visit(entry.first);
  }
  template <class Visit> void forEachDisplaced(Visit visit) const {
    for (const auto &entry : displaced_) visit(entry.first.first, entry.first.second);
  }

  /// The atlas was repacked: later Text builds carry its new revision.
  void invalidateGlyphs(GlyphAtlasId atlas);
  bool hasInvalidatedGlyphs() const { return !invalidatedAtlases_.empty(); }
  /// Visit each cached Text that uses an invalidated atlas, then forget the
  /// invalidations. `visit` must not evict.
  template <class Visit> void takeInvalidatedText(Visit visit) {
    if (invalidatedAtlases_.empty()) return;
    for (const auto &[geom, atlases] : glyphAtlases_)
      for (const GlyphAtlasId atlas : atlases)
        if (invalidatedAtlases_.count(atlas)) {
          visit(geom);
          break;
        }
    invalidatedAtlases_.clear();
  }

private:
  // Every mesh below is charged here, so it is declared before them.
  MeshBudget budget_;

  Entry build(const X3DNode *geom, const X3DNode *owner, const BuildInputs &inputs,
              bool deferNormals);

  // Index the file scope too, so a label repeated across many Inlines
  // searches only meshes built with the same fonts. Check fields on a hit.
  using Contents = std::multimap<std::pair<std::size_t, FontScope>, const X3DNode *>;
  std::optional<std::size_t> contentHash(const X3DNode &geom, const BuildInputs &inputs);

  struct Slot {
    Entry entry;
    std::optional<Contents::iterator> content{};
  };
  std::unordered_map<const X3DNode *, Slot> raw_;
  Contents contents_;
  geometry_content::ValueHashes valueHashes_;
  std::map<std::pair<const X3DNode *, const X3DNode *>, Entry> displaced_; // (geometry, owner)
  // A bake depends on the raw mesh as well as the plan, since displaced
  // variants of one geometry differ. Raw entries keep the pointer keys alive.
  struct Bake {
    MeshRef mesh;
    MeshBudget::Charge charge{};
  };
  using BakedVariants = std::unordered_map<const MeshData *, std::map<std::string, Bake>>;
  std::unordered_map<const X3DNode *, BakedVariants> baked_;
  // The same bakes by raw mesh and plan, for the other geometry sharing that
  // mesh. An expired `raw` means its address may have been reused.
  struct SharedBake {
    std::weak_ptr<const MeshData> raw, baked;
    std::weak_ptr<const void> charge;
  };
  std::map<std::pair<const MeshData *, std::string>, SharedBake> sharedBakes_;
  std::size_t sharedBakesSweep_ = 64; // drop expired bakes at this size

  // A rounded bake need not retain even the rank of its source. Keep the
  // source relationship without extending the lifetime of either mesh.
  using WeakMesh = std::weak_ptr<const MeshData>;
  struct Chart {
    WeakMesh raw;
    std::vector<std::pair<std::size_t, TextureTransform2DParams>> mapping;
    std::map<std::size_t, std::shared_ptr<const Frames>> channels;
    // On a raw mesh, permit different bakes with equal linear effects to
    // share coefficients. The active channels above own those coefficients.
    using Key = std::tuple<std::size_t, double, double, int>;
    std::map<Key, std::weak_ptr<const Frames>> variants;
  };
  std::map<WeakMesh, Chart, std::owner_less<>> charts_;
  std::size_t chartSweep_ = 64;
  // Count unique coefficient elements retained by this cache. A weak key may
  // expire between sweeps, so refresh this conservative count under pressure.
  std::size_t retainedFrames_ = 0;
  void sweepCharts(bool force = false);

  // Each Text's Ready atlases, including empty meshes suppressed by
  // conflicting atlas IDs.
  std::unordered_map<const X3DNode *, std::unordered_set<GlyphAtlasId>> glyphAtlases_;
  std::unordered_map<GlyphAtlasId, std::uint64_t> atlasRevisions_;
  std::unordered_set<GlyphAtlasId> invalidatedAtlases_;
};

} // namespace x3d::runtime::extract

#endif
