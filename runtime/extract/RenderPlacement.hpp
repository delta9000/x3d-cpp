// One rendered placement and the light scopes that apply to it.
#ifndef X3D_RUNTIME_EXTRACT_RENDER_PLACEMENT_HPP
#define X3D_RUNTIME_EXTRACT_RENDER_PLACEMENT_HPP

#include "EnvironmentLight.hpp"
#include "Particles.hpp"
#include "RenderItem.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace x3d::runtime::hanim { struct SkinBinding; }

namespace x3d::runtime::extract {

struct VolumeDesc;

/// Ascending light indices, shared by every placement the same lights reach, so
/// a scene of n placements and m lights does not hold n x m indices.
class LightSet {
public:
  LightSet() = default;
  LightSet(std::vector<std::size_t> indices)
      : indices_(indices.empty() ? nullptr
                                 : std::make_shared<const std::vector<std::size_t>>(std::move(indices))) {}

  const std::vector<std::size_t> &indices() const {
    static const std::vector<std::size_t> none;
    return indices_ ? *indices_ : none;
  }
  bool empty() const { return !indices_; }
  std::size_t size() const { return indices().size(); }
  std::size_t operator[](std::size_t i) const { return indices()[i]; }
  auto begin() const { return indices().begin(); }
  auto end() const { return indices().end(); }
  friend bool operator==(const LightSet &a, const LightSet &b) {
    return a.indices_ == b.indices_ || a.indices() == b.indices();
  }

private:
  std::shared_ptr<const std::vector<std::size_t>> indices_; // null when empty
};

struct RenderItem {
  PathKey path;                       // full root..leaf node chain (identity).
  Mat4 worldTransform = Mat4::identity(); // per-PATH world matrix (re-accumulated).
  GeomId geometry;                    // content identity of the mesh.
  MaterialDesc material;
  std::optional<ShaderProgramDesc> shaderProgram;  // absent = fixed-function path
  // Local-frame AoS mesh, shared by GeomId (ADR-0045). Always non-null.
  // Use geometry_ext.is_packed() to select the payload: packed items use
  // geometry_ext.packed and carry emptyMeshRef() here.
  MeshRef mesh = emptyMeshRef();
  struct SkinDesc {
    std::shared_ptr<const hanim::SkinBinding> binding;
    std::uint64_t poseVersion = 0;
    bool operator==(const SkinDesc &) const = default;
  };
  std::optional<SkinDesc> skin;
  // §41 volume rendering (Volume.hpp): present only on the placement of a
  // VolumeData, IsoSurfaceVolumeData or SegmentedVolumeData node, whose mesh
  // is the box of the node's dimensions. Its textures are resolved.
  std::shared_ptr<const VolumeDesc> volume;
  // §40 particles (Particles.hpp): present only on a ParticleSystem placement.
  // Its mesh is the GEOMETRY template (empty for the other types); the live
  // particles come from SceneExtractor::particleFrame / particleMesh.
  std::optional<ParticleDesc> particles;

  // is_packed() selects the owned packed slabs; otherwise use mesh above.
  Geometry geometry_ext;

  // indices into SceneExtractor::snapshotLights() for lights that
  // illuminate this placement. Global lights (LightDesc::global==true) appear
  // for every item; scoped lights (global==false) appear only when their
  // scopeRoot is an ancestor-or-equal of this item's PathKey.
  LightSet lights;

  // §24.4.4: index into SceneExtractor::snapshotLocalFogs() for the nearest
  // enabled LocalFog whose scopePath is a prefix of this item's PathKey, or
  // -1 when no LocalFog applies (global Fog governs). A LocalFog is
  // bound-independent and applies only within its enclosing grouping node.
  int localFog = -1;
  // (§11.4.1): the enabled ClipPlanes in scope for this placement,
  // resolved to world space (fixed capacity — see ClipPlaneList). A ClipPlane
  // affects the following siblings (and their subtrees) within its parent
  // grouping node; this carries those accumulated down the walk. Empty when no
  // enabled plane applies.
  ClipPlaneList clipPlanes;

  // (§23.4.4): set when this item's origin is beyond the effective far
  // distance (Viewpoint.farDistance, else NavigationInfo.visibilityLimit). A
  // far-cull hint — the item is still emitted; a consumer may skip drawing it.
  bool beyondVisibilityLimit = false;

  // §35 layer membership: the ordinal of the layer this placement belongs to
  // (0 = content outside any LayerSet layer; k = the k-th LayerSet.layers entry).
  // A renderer draws it with the matching LayerDesc from layers().
  int layer = 0;
  // §35.4.3 render-surface region, composed from the layer's viewport and any
  // Viewport grouping node or LayoutGroup.viewport on the path (ADR-0035).
  // Full surface when none applies; viewportRegion() maps it to pixels.
  ViewportFractions viewport;
  // §36.4.3: the rectangle of the LayoutLayer the item belongs to, which clips
  // the layer's content, in surface fractions. A scissor only: the item is still
  // projected into `viewport` and drawn where both regions overlap
  // (clipRegion() maps it to pixels). Full surface outside a LayoutLayer with a
  // Layout. A change replaces the delta() baseline.
  ViewportFractions clip;

  // X3DShapeNode.castShadow (X3D default TRUE): whether this shape occludes
  // light for shadow generation. The renderer's shadow-visibility query only
  // considers shapes with castShadow == true (§17; technique is consumer-defined
  // — see ADR-0028). Carried, not interpreted, by the SDK.
  bool castShadow = true;

  // §18.4.7 (X3D 4.1): the RenderedTexture whose scene (its `children`) holds
  // this placement, or null for the main scene. The main pass and layers skip
  // these; the consumer draws them into that texture (renderedTextures()).
  // Paths of such placements start with the RenderedTexture node.
  const X3DNode *renderedTexture = nullptr;

  // What the placement is for. §37 collision geometry reached through a
  // RigidBodyCollection or a CollisionSensor's collider is not part of the
  // visual scene: it is emitted only with MeshBuildOptions::emitCollisionProxies,
  // as CollisionProxy. A CollidableShape placed in the transformation
  // hierarchy draws as Visual (§37.4.3).
  enum class Role { Visual, CollisionProxy };
  Role role = Role::Visual;
};

// §42 texture projector scope (ADR-0061): a global projector lights every
// placement of its layer; a scoped one only placements whose path passes through
// its enclosing grouping placement (a root-level projector lights the whole scene).
bool projectorApplies(const ProjectorDesc &p, const RenderItem &item);

/// A global EnvironmentLight lights every placement of its layer; a scoped one
/// only placements whose path passes through its enclosing grouping placement.
bool environmentLightApplies(const EnvironmentLightDesc &L, const RenderItem &item);

/// ISO/IEC 19775-1 §17.2.1.2 light scope, the rule behind
/// SceneExtractor::lightsOf(): whether light `L` reaches the placement. A
/// global light lights every placement of its layer and scene (main or one
/// RenderedTexture's); a light with global FALSE only placements whose path
/// passes through its enclosing grouping placement; one at the scene root is
/// scene-wide. For a host that holds LightDescs without their snapshot
/// indices.
bool lightApplies(const LightDesc &L, const RenderItem &item);
bool lightApplies(const LightDesc &L, const PathKey &path);

/// The fog that applies to the placement (§24.4.3): its LocalFog, an index
/// into `localFogs` (SceneExtractor::snapshotLocalFogs()), else the layer's
/// bound Fog.
FogDesc fogOfItem(const RenderItem &item, const FogDesc &bound,
                  const std::vector<LocalFogDesc> &localFogs);

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_RENDER_PLACEMENT_HPP
