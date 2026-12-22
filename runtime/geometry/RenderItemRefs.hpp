// Placement keys and immutable geometry handles for traversal and picking.
#ifndef X3D_RUNTIME_EXTRACT_RENDERITEMREFS_HPP
#define X3D_RUNTIME_EXTRACT_RENDERITEMREFS_HPP

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime::extract {

using x3d::nodes::X3DNode;

// PathKey — the per-path identity of a renderable placement.
//
// A PathKey is the full root..leaf chain of node pointers leading to a
// geometry-bearing Shape. Identity is the entire vector compared element-wise:
// two PathKeys are equal iff they are the same length and every node pointer
// matches. The hash below is a hashmap bucket key only — it is intentionally
// lossy and must never be used as identity (a hash collision must fall through
// to full-vector equality, never alias two distinct placements). This closes
// the hash-collision-aliasing flaw from the design review.
using PathKey = std::vector<const X3DNode *>;

// Full-vector equality functor for use as an unordered_map KeyEqual.
struct PathKeyEqual {
  bool operator()(const PathKey &a, const PathKey &b) const;
};

// Bucket-only hash. not identity — combines the pointer chain into a bucket
// index; collisions are resolved by PathKeyEqual.
struct PathKeyHash {
  std::size_t operator()(const PathKey &p) const;
};

// RenderItemId — a dense uint32 handle into the extractor's path-interning
// table. Stable across frames while topology is stable. not a raw hash and not
// a pointer: it is an opaque dense index the consumer can use as an array key.
// Structural replacement/fullSnapshot resets the baseline and may reuse IDs.
using RenderItemId = std::uint32_t;
inline constexpr RenderItemId kInvalidRenderItemId = 0xFFFFFFFFu;

// GeomId — content identity of a mesh. Two placements with an equal GeomId
// reference identical geometry content (upload-once / instance-N). contentVersion
// is opaque: it distinguishes TextureTransform-baked / HAnimSegment-deformed
// variants of one node as well as later content revisions. Do not interpret it
// as a field-write count or require +1 arithmetic. A full baseline resets it.
struct GeomId {
  const X3DNode *node = nullptr;
  std::uint32_t contentVersion = 0;

  bool operator==(const GeomId &o) const {
    return node == o.node && contentVersion == o.contentVersion;
  }
  bool operator!=(const GeomId &o) const { return !(*this == o); }
};

// Bucket-only hash for GeomId (consumer GpuMesh caches key on this).
struct GeomIdHash {
  std::size_t operator()(const GeomId &g) const;
};

struct MeshData;
struct PackedMesh;

// MeshRef — shared, immutable handle to one MeshData (ADR-0045).
//
// A RenderItem is per-placement; a MeshData is per-content. N placements of one
// DEF'd geometry (the DEF/USE instancing shape, and the whole point of GeomId)
// share one MeshData allocation, so host RAM stays O(distinct content) rather
// than O(placements). Before this was a handle, 200 USEs of one 19,602-triangle
// IndexedFaceSet retained 493 MiB of duplicated vertex/index buffers and burned
// ~1.08 s re-tessellating identical content.
//
// immutable by contract (shared_ptr<const MeshData>): a mesh is never edited in
// place once emitted, because a co-owning placement would see the edit. The
// delta() geometry-change path therefore builds a NEW MeshData and bumps
// GeomId::contentVersion — which is exactly the signal a consumer's GeomId-keyed
// GPU cache already uses to orphan the stale buffer.
//
// never null on an emitted RenderItem: a Packed-geometry item (emitPacked) and a
// default-constructed RenderItem both point at the shared empty mesh, so
// `item.mesh->positions` is always safe to dereference without a null check.
using MeshRef = std::shared_ptr<const MeshData>;

// The single shared empty mesh. Used as the never-null default so consumers can
// dereference MeshRef unconditionally.
const MeshRef &emptyMeshRef();

// An immutable packed payload, shared by every placement of one geometry node
// like MeshRef.
using PackedMeshRef = std::shared_ptr<const PackedMesh>;

// Use RenderItem::geometry_ext.is_packed() to select the packed payload here
// or the shared RenderItem::mesh AoS payload.
struct Geometry {
  enum class Kind { AoS, Packed };
  Kind kind = Kind::AoS;
  // Non-null when kind == Packed (binary geometry resolver); null otherwise.
  PackedMeshRef packed;
  bool is_packed() const { return kind == Kind::Packed; }
};

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_RENDERITEMREFS_HPP
