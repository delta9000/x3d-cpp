// Snapshot traversal, placement emission and mesh publication.
#include "SceneExtractor.hpp"
#include "extract/scene_extractor/SceneExtractorDetail.hpp"
#include "extract/scene_extractor/GeometryContent.hpp"
#include "Billboard.hpp"
#include "FieldRead.hpp"
#include "LocalFogSystem.hpp"
#include "MaterialSystem.hpp"
#include "NodeKind.hpp"
#include "PackedMeshView.hpp"
#include "ParticleSystemSim.hpp"
#include "ShaderExtract.hpp"
#include "ShaderSystem.hpp"
#include "TextExtract.hpp"
#include "TextSystem.hpp"
#include "TextureExtract.hpp"
#include "TransformSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "Volume.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/Cone.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <bit>
#include <cmath>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string_view>

namespace x3d::runtime::extract {

// Only the exact generated Transform has these fixed field accessors.
const x3d::nodes::Transform *SceneExtractor::Impl::plainTransform(const X3DNode *n) {
  return typeid(*n) == typeid(x3d::nodes::Transform)
      ? &x3d::core::nodeCast<const x3d::nodes::Transform>(*n) : nullptr;
}

bool SceneExtractor::Impl::hasZeroScale(const x3d::nodes::Transform &t) {
  const auto &s = t.getScale();
  return s.x == 0 || s.y == 0 || s.z == 0;
}

namespace {
Mat4 localMatrixOf(const x3d::nodes::Transform &t) {
  return transformMatrix(t.getTranslation(), t.getRotation(), t.getScale(),
                         t.getCenter(), t.getScaleOrientation());
}
} // namespace

SceneExtractor::SceneExtractor(const X3DExecutionContext &ctx, const Scene &scene,
                               MeshBuildOptions meshOptions,
                               TextureResolver textureResolver,
                               TextureResolverWithBase textureResolverWithBase,
                               std::string baseUrl, ResourceResolver resourceResolver)
  : SceneExtractor(std::make_unique<Impl>(ctx, scene, std::move(meshOptions),
                                          std::move(textureResolver),
                                          std::move(textureResolverWithBase),
                                          std::move(baseUrl), std::move(resourceResolver))) {}

SceneExtractor::SceneExtractor(std::unique_ptr<Impl> impl)
  : impl_(std::move(impl)), index_(impl_->index_), liveIds_(impl_->liveIds_) {}

SceneExtractor::SceneExtractor(const SceneExtractor &other)
  : SceneExtractor(std::make_unique<Impl>(*other.impl_)) {}

SceneExtractor::SceneExtractor(SceneExtractor &&) noexcept = default;
SceneExtractor::~SceneExtractor() = default;

SceneExtractor::Impl::Impl(const X3DExecutionContext &ctx, const Scene &scene,
                           MeshBuildOptions &&meshOptions,
                           TextureResolver &&textureResolver,
                           TextureResolverWithBase &&textureResolverWithBase,
                           std::string &&baseUrl, ResourceResolver &&resourceResolver)
  : ctx_(ctx), scene_(scene), meshOptions_(std::move(meshOptions)),
      textureResolver_(std::move(textureResolver)),
      textureResolverWithBase_(std::move(textureResolverWithBase)),
      baseUrl_(std::move(baseUrl)),
      resourceResolver_(resourceResolver
                            ? std::make_shared<ResourceResolver>(std::move(resourceResolver))
                            : nullptr) {
  configureTextureRefresh();
  // §15.4.2 outputs come from the layout this extractor draws.
  if (auto *text = ctx_.findSystem<TextSystem>())
    text->setFontMetrics(meshOptions_.fontMetrics, meshOptions_.fontShaper);
}

RenderDelta SceneExtractor::fullSnapshot(std::optional<std::size_t> view) {
  impl_->selectView(view);
  return impl_->fullSnapshot();
}

RenderDelta SceneExtractor::delta(std::optional<std::size_t> view) {
  return impl_->finished(impl_->deltaWalk(view));
}

bool SceneExtractor::Impl::selectView(std::optional<std::size_t> index) {
  std::optional<ViewEye> eye;
  if (index) {
    const auto *selected = ctx_.drawViewEye(*index);
    if (!selected) throw std::out_of_range("view has no eye");
    eye = *selected;
  }
  const auto surface = ctx_.viewSurface(index);
  const bool replace = viewIndex_ != index || (index && surface != selectedSurface_) ||
      (lastDeltaGen_ == ctx_.tickGeneration() && selectedEye_ != eye);
  viewIndex_ = index;
  selectedEye_ = eye;
  selectedSurface_ = surface;
  return replace;
}

SceneExtractor::PathIndex::const_iterator
SceneExtractor::findPath(const PathKey &path, std::size_t hash) const {
  return impl_->findPath(path, hash);
}

void SceneExtractor::configureTextureRefresh() const { impl_->configureTextureRefresh(); }

RenderDelta SceneExtractor::Impl::fullSnapshot() { return finished(snapshot(false)); }

bool SceneExtractor::Impl::budgetExceeded() const {
  return walkBudget_.tripped || collectTruncated_;
}

SceneExtractor::Impl::ViewScope::ViewScope(const Impl &s) : self(s) {
  if (self.viewScopes_++ == 0) self.viewMemo_.clear();
}

SceneExtractor::Impl::ViewScope::~ViewScope() {
  if (--self.viewScopes_ == 0) self.viewMemo_.clear();
}

SFVec3f SceneExtractor::Impl::eyeWorld() const { return eyeWorld(ctx_.activeLayer()); }
SFVec3f SceneExtractor::Impl::upWorld() const { return upWorld(ctx_.activeLayer()); }

SFVec3f SceneExtractor::Impl::eyeWorld(const X3DNode *layer) const {
  return viewScopes_ ? passView(layer).first : viewOf(layer).first;
}

SFVec3f SceneExtractor::Impl::upWorld(const X3DNode *layer) const {
  return viewScopes_ ? passView(layer).second : viewOf(layer).second;
}

SFVec3f SceneExtractor::Impl::eyeWorld(const PathKey &path) const {
  return eyeWorld(viewScopeOf(path));
}

SFVec3f SceneExtractor::Impl::upWorld(const PathKey &path) const {
  return upWorld(viewScopeOf(path));
}

auto SceneExtractor::Impl::SnapshotMemo::keyOf(const X3DNode &node) -> std::optional<Key> {
  enum Kind : std::uint32_t { Box, Sphere, Cone, Cylinder };
  const auto bits = [](float value) { return std::bit_cast<std::uint32_t>(value); };
  const auto &type = typeid(node);
  if (type == typeid(x3d::nodes::Box)) {
    const auto &box = x3d::core::nodeCast<const x3d::nodes::Box>(node);
    const auto &size = box.getSize();
    return Key{Box, bits(size.x), bits(size.y), bits(size.z), box.getSolid()};
  }
  if (type == typeid(x3d::nodes::Sphere)) {
    const auto &sphere = x3d::core::nodeCast<const x3d::nodes::Sphere>(node);
    return Key{Sphere, bits(sphere.getRadius()), 0, 0, sphere.getSolid()};
  }
  if (type == typeid(x3d::nodes::Cone)) {
    const auto &cone = x3d::core::nodeCast<const x3d::nodes::Cone>(node);
    const std::uint32_t flags = cone.getSolid() | (cone.getSide() << 1) |
                                (cone.getBottom() << 2);
    return Key{Cone, bits(cone.getBottomRadius()), bits(cone.getHeight()), 0, flags};
  }
  if (type == typeid(x3d::nodes::Cylinder)) {
    const auto &cylinder = x3d::core::nodeCast<const x3d::nodes::Cylinder>(node);
    const std::uint32_t flags = cylinder.getSolid() | (cylinder.getSide() << 1) |
                                (cylinder.getBottom() << 2) | (cylinder.getTop() << 3);
    return Key{Cylinder, bits(cylinder.getRadius()), bits(cylinder.getHeight()), 0, flags};
  }
  return std::nullopt;
}

MaterialDesc SceneExtractor::Impl::SnapshotMemo::baseMaterial(const X3DNode *appearance,
                                                              const X3DNode *geometry) {
  if (!appearance) return materialOf(nullptr, geometry);
  const auto key = std::make_pair(appearance, geometry);
  if (const auto found = materials.find(key); found != materials.end()) return found->second;
  auto material = materialOf(appearance, geometry);
  // Keep only descriptors that can be copied without allocating. Texture
  // enrichment and resolution still run against each emitted placement.
  if (materials.size() < maxEntries && material.textures.empty() &&
      !material.backMaterial && !material.acoustic)
    materials.emplace(key, material);
  return material;
}

// An exact primitive with just a fixed-function surface has no further
// placements. Read its live inputs once for emission, dependency registration
// and the remaining visits, including the no-Appearance case.
struct SceneExtractor::Impl::PrimitiveShape {
  const nodes::Appearance *appearance = nullptr;
  const nodes::Material *material = nullptr;

  bool read(const nodes::Shape &shape, const X3DNode &geometry, const Scene &scene) {
    // Only an Inline has implicit child-scene edges. The exact types checked
    // here have the same children inside and outside a mounted scene.
    if (shape.getIS() || geometry.getIS() || geometry.getMetadata() ||
        !SnapshotMemo::keyOf(geometry)) return false;
    const auto *app = shape.getAppearance().get();
    if (!app) return !authored(scene, {&shape, &geometry});
    if (typeid(*app) != typeid(nodes::Appearance)) return false;
    appearance = &x3d::core::nodeCast<const nodes::Appearance>(*app);
    if (appearance->getIS() || appearance->getMetadata() || appearance->getBackMaterial() ||
        appearance->getTexture() || appearance->getTextureTransform() ||
        !appearance->getShaders().empty() || appearance->getAcousticProperties() ||
        appearance->getFillProperties() || appearance->getLineProperties() ||
        appearance->getPointProperties()) return false;
    const auto *front = appearance->getMaterial().get();
    if (!front || typeid(*front) != typeid(nodes::Material)) return false;
    material = &x3d::core::nodeCast<const nodes::Material>(*front);
    return !material->getIS() && !material->getMetadata() && !material->getAmbientTexture() &&
           !material->getDiffuseTexture() && !material->getEmissiveTexture() &&
           !material->getNormalTexture() && !material->getOcclusionTexture() &&
           !material->getShininessTexture() && !material->getSpecularTexture() &&
           !authored(scene, {&shape, app, front, &geometry});
  }

  // Author fields elsewhere in the scene do not affect these nodes.
  static bool authored(const Scene &scene, std::initializer_list<const X3DNode *> nodes) {
    if (!scene.authorFields || scene.authorFields->entryCount() == 0) return false;
    for (const X3DNode *node : nodes)
      if (scene.authorFields->hasAuthorFields(*node)) return true;
    return false;
  }

  MaterialDesc descriptor() const {
    if (!material) return materialOf(nullptr);
    MaterialDesc m;
    m.alphaMode = matsys::alphaModeFromToken(to_string(appearance->getAlphaMode()));
    m.alphaCutoff = appearance->getAlphaCutoff();
    m.model = MaterialModel::Phong;
    m.emissive = material->getEmissiveColor();
    m.normalScale = material->getNormalScale();
    m.transparency = material->getTransparency();
    m.phong.diffuse = material->getDiffuseColor();
    m.phong.specular = material->getSpecularColor();
    m.phong.shininess = material->getShininess();
    m.phong.ambientIntensity = material->getAmbientIntensity();
    m.phong.occlusionStrength = material->getOcclusionStrength();
    return m;
  }
};

RenderDelta SceneExtractor::Impl::snapshot(bool retainPaths) {
  const ViewScope view(*this);
  syncSkinChanges();
  visibility_ = currentVisibilityInputs();
  if (!retainPaths) {
    visibilityCache_.reset();
    items_.clear();
    index_.clear();
    scopedPaths_.clear();
    freeIds_.clear();
  }
  transformDeps_.clear();
  viewDependentItems_.clear();
  lodFrames_.clear();
  selectionPlacements_.clear();
  nextDiscoveryOrder_ = 0;
  deltaLocalXf_.clear();
  deltaSources_.clear();
  worldSources_.clear();
  worldSourcesRevision_.reset();
  lightDeps_.clear();
  geomDeps_.clear();
  skinPoseDeps_.clear();
  skinBindingDeps_.clear();
  skinBindFrames_.clear();
  skinDisplacerInputs_.clear();
  materialDeps_.clear();
  itemStateDeps_.clear();
  scopedStateDeps_.clear();
  viewScopedFrames_.clear();
  layoutClips_.clear();
  geomOwners_.clear();
  disPduPaths_.clear();
  disPduPathSet_.clear();
  nurbsSetOf_.clear();
  // One node pass per topology revision says which whole-scene collections
  // can find anything. A selection refresh reuses it; a full snapshot
  // retakes it, since a host may have edited the roots without the context.
  refreshCensus(!retainPaths);
  for (const X3DNode *n : census_.nurbsSets)
    for (const auto &member : geombounds::getField<MFNode>(*n, "geometry", {}))
      if (member) nurbsSetOf_.try_emplace(member.get(), n);
  if (!retainPaths) {
    // GeomIds stay unique for the extractor's lifetime: a full walk rebuilds
    // every mesh, so each live geometry moves to a version no host has seen.
    // A dead node's entry is dropped, and new entries start above its last
    // version, so a node allocated at a freed address cannot repeat a GeomId.
    // (A version at the type's limit saturates; advancing it throws first.)
    const auto &live = ctx_.sceneNodes();
    for (auto it = geomVersions_.begin(); it != geomVersions_.end();) {
      if (!live.count(it->first)) {
        const std::uint32_t next = it->second == std::numeric_limits<std::uint32_t>::max()
            ? it->second : it->second + 1;
        geomVersionFloor_ = std::max(geomVersionFloor_, next);
        it = geomVersions_.erase(it);
      } else {
        advanceGeometryVersion(it->first);
        ++it;
      }
    }
    meshContentVersions_.clear();
  }
  unplacedGeometry_.clear();
  unplacedPaths_.clear();
  entryMatrix_.clear();
  skippedGeometry_.clear(); // Recount unsupported drops for this full walk.
  failedGeometry_.clear();
  geometryDiagnostics_.clear();
  // ADR-0045: a full walk is authoritative — it must re-read current field
  // state, so no mesh survives from a previous snapshot. Within this walk the
  // caches then collapse N placements onto one build/one allocation.
  if (!retainPaths) {
    rawMeshCache_.clear();
    displacedMeshCache_.clear();
    bakedMeshCache_.clear();
    glyphAtlasDeps_.clear();
    invalidatedGlyphAtlases_.clear();
    dormantGeometry_.clear();
    dormantOwners_.clear();
    textureMemo_.clear();
    staleTextures_.clear();
    // Node-keyed state that outlives a walk must not survive its node: a new
    // node allocated at a freed address would inherit it (ABA). zeroScaled_
    // is refilled by this walk; skin bindings (which hold raw joint pointers)
    // and hand-out state keep only entries for nodes still in the scene. A
    // live humanoid's binding is dropped by syncSkinChanges when its joints
    // change.
    zeroScaled_.clear();
    pruneDeadNodeKeys();
  } else if (textInvalidated_) {
    std::vector<const X3DNode *> texts;
    for (const auto &cached : rawMeshCache_)
      if (dynamic_cast<const x3d::nodes::Text *>(cached.first)) texts.push_back(cached.first);
    for (const auto &cached : displacedMeshCache_)
      if (dynamic_cast<const x3d::nodes::Text *>(cached.first.first))
        texts.push_back(cached.first.first);
    for (const X3DNode *text : texts) {
      evictMeshCache(text);
      advanceGeometryVersion(text);
    }
  }
  textInvalidated_ = false; // every Text is laid out on this walk
  pendingMaterials_.clear();
  pendingGeometry_.clear();
  shaderMemo_.clear();
  ++shaderEpoch_; // re-select every Appearance's shader on this walk.

  // one node-visit budget shared across this snapshot's light collection
  // and geometry walk, bounding an acyclic "doubling DAG" fan-out.
  // Lights, LocalFogs and geometry each walk the scene with their own
  // budget, so a wide flat scene cannot spend the geometry walk's visits.
  meshOptions_.budget.check("fullSnapshot");
  walkBudget_ = WalkBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  sizeDropped_.clear();
  WalkBudget lightBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  WalkBudget fogBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);

  // collect all active lights once per snapshot. emit() uses this to
  // tag each RenderItem with the lights whose scope covers its PathKey.
  if (census_.lights) {
    LightSystem ls = lightSystem();
    lights_ = ls.collect(scene_, ctx_.geoProjection(), lightBudget,
                         eyeWorld(), &lightDeps_,
                         upWorld());
  } else {
    lights_.clear(); // no light node is reachable: nothing to collect or track
    lightDeps_.eye = eyeWorld();
    lightDeps_.up = upWorld();
  }

  // §24.4.4: collect all enabled LocalFogs once per snapshot. emit() tags each
  // RenderItem with the nearest one whose scopePath prefixes its PathKey.
  if (census_.localFogs) {
    localFogs_ = localFogSystem().collect(scene_, ctx_.geoProjection(), fogBudget,
                                          eyeWorld(), &scopedStateDeps_);
    // A fog distance frame below a Billboard changes with the selected eye.
    if (selectedEye_) {
      LocalXfCache local;
      for (const auto &fog : localFogs_)
        if (std::ranges::any_of(fog.scopePath, [](const auto *node) {
              return hasNodeKind(node, kKindBillboard);
            }))
          viewScopedFrames_.emplace(fog.scopePath, worldAlongPath(fog.scopePath, local));
    }
  } else {
    localFogs_.clear();
  }
  collectTruncated_ = lightBudget.tripped || fogBudget.tripped;

  const auto fogDeps = scopedStateDeps_;
  for (const X3DNode *node : fogDeps)
    if (auto origin = geombounds::getNode(*node, "geoOrigin"))
      scopedStateDeps_.insert(origin.get());

  RenderDelta delta;
  // root-level ClipPlanes are walked in document order too, so a
  // root plane affects the following root nodes. activeClips_ is reset here and
  // scoped per grouping node inside walk().
  activeClips_.clear();
  PathKey rootPath;
  // §35.4.2: with a LayerSet, the content outside it is layer 0, rendered only
  // when LayerSet.order lists ordinal 0.
  const X3DNode *layerSet = rootLayerSet();
  const bool layerZeroRendered = !layerSet || layerSetOrderLists(*layerSet, 0);
  ExternalGeometryAnswers externalAnswers;
  SnapshotMemo snapshotMemo;
  auto *memo = retainPaths ? nullptr : &snapshotMemo;
  // A node listed twice under one parent (here: twice at the root) has one
  // PathKey, so it is one placement; walking it again would only repeat it.
  std::unordered_set<const X3DNode *> walkedRoots;
  if (!snapped_) {
    // Root width also estimates placements when many roots USE one geometry.
    // Bound both hints independently of the authored counts.
    constexpr std::size_t maxInitialReserve = 16'384;
    const auto roots = std::min({scene_.rootNodes.size(), walkBudget_.remaining,
                                 maxInitialReserve});
    const auto placements = std::min({std::max(roots, census_.geometries),
                                      walkBudget_.remaining, maxInitialReserve});
    index_.reserve(placements);
    walkedRoots.reserve(roots);
    delta.added.reserve(placements);
    entryMatrix_.reserve(std::min({ctx_.sceneNodes().size(), walkBudget_.remaining,
                                   maxInitialReserve}));
  }
  for (const auto &root : scene_.rootNodes) {
    if (!root) continue;
    if (maybeClipPlane(root.get(), Mat4::identity(), rootPath)) continue;
    if (root.get() != layerSet && !layerZeroRendered) continue;
    if (!walkedRoots.insert(root.get()).second) continue;
    walk(root.get(), Mat4::identity(), rootPath, delta, externalAnswers, memo);
  }
  // §18.4.7: each RenderedTexture's scene, on paths starting at the texture
  // node (the origin of its children); ClipPlanes there scope as at a root.
  renderedTextureNodes_ = census_.renderedTextures ? rendered::collect(scene_)
                                                   : std::vector<const X3DNode *>{};
  fontLibraryNodes_ = census_.fontLibraries ? collectFontLibraries(scene_)
                                            : std::vector<const X3DNode *>{};
  for (const X3DNode *texture : renderedTextureNodes_) {
    activeClips_.clear();
    PathKey path{texture};
    std::unordered_set<const X3DNode *> walkedChildren;
    for (const auto &child : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
             *texture, "children", {})) {
      if (!child || maybeClipPlane(child.get(), Mat4::identity(), path)) continue;
      if (!walkedChildren.insert(child.get()).second) continue;
      walk(child.get(), Mat4::identity(), path, delta, externalAnswers, memo);
    }
  }
  liveIds_.clear();
  ++liveEpoch_;
  if (!snapped_) liveIds_.reserve(delta.added.size());
  // Each placement is announced once even if two walk branches reach its path.
  std::erase_if(delta.added, [&](RenderItemId id) { return !liveIds_.insert(id).second; });
  dropCoveredLightSelections();
  if (!retainPaths) {
    // A selection walk (retainPaths) runs inside delta(), which compares the
    // camera / background / fog against the previous delta's baseline after
    // the walk; only a full baseline replaces those values here.
    publishedLights_ = lights_;
    deltaCamera_ = ctx_.cameraOf(ctx_.activeLayer(), viewIndex_.value_or(0));
    deltaBackgroundRevision_ = refreshBackground();
    deltaFog_ = currentFog(ctx_.activeLayer());
  }
  delta.cameraChanged = true;
  delta.backgroundChanged = true;
  delta.fogChanged = true;
  delta.lightsChanged = true;
  lightFrameDirty_ = true;
  snapped_ = true;
  remainingVisits_ = walkBudget_.remaining;
  topologyRevision_ = ctx_.sceneTopologyRevision();
  lastDeltaGen_ = ctx_.tickGeneration(); // seed the one-delta-per-tick guard.
  return delta;
}

RenderDelta SceneExtractor::Impl::finished(RenderDelta d) {
  // Queries can skip any number of deltas, including remove/add of the same ID.
  if (visibilityCache_) {
    auto &cache = *visibilityCache_;
    for (const auto *ids : {&d.removed, &d.added, &d.updatedTransform, &d.updatedGeometry,
                            &d.updatedSkinPose})
      for (auto id : *ids) cache.invalidate(id);
    // Ordinary triangle bounds are independent of material colours and textures.
    for (auto id : d.updatedMaterial)
      if (cache.special.contains(id) || items_[id].shaderProgram) cache.invalidate(id);
  }
  d.truncated = budgetExceeded() || !sizeDropped_.empty();
  return d;
}

const ParticleFrame *SceneExtractor::particleFrame(RenderItemId id) const {
  const RenderItem &rec = item(id);
  const auto *sim = context().findSystem<ParticleSystemSim>();
  return rec.particles && sim ? sim->frame(rec.particles->node) : nullptr;
}

MeshData SceneExtractor::particleMesh(RenderItemId id, const SFVec3f &cameraRight,
                                      const SFVec3f &cameraUp) const {
  const ParticleFrame *frame = particleFrame(id);
  if (!frame) return {};
  const RenderItem &rec = item(id);
  const Mat4 toLocal = rec.worldTransform.inverse();
  ParticleView view{toLocal.transformDirection(cameraRight), toLocal.transformDirection(cameraUp)};
  // §40.4.5: a Material in the appearance overrides the colour ramp.
  const auto appearance = geombounds::getNode(*rec.particles->node, "appearance");
  const bool rampColors = !(appearance && geombounds::getNode(*appearance, "material"));
  return extract::particleMesh(*frame, view,
                               frame->type == ParticleGeometry::Geometry ? rec.mesh.get() : nullptr,
                               rampColors);
}

const X3DNode * SceneExtractor::Impl::rootLayerSet() const {
  for (const auto &root : scene_.rootNodes)
    if (layering::isLayerSet(root.get())) return root.get();
  return nullptr;
}

bool SceneExtractor::Impl::layerSetOrderLists(const X3DNode &set, int ordinal) {
  const auto order = geombounds::getField<std::vector<int>>(set, "order", {0});
  return std::find(order.begin(), order.end(), ordinal) != order.end();
}

ViewportFractions SceneExtractor::Impl::viewportFractionsOf(const X3DNode &viewport) {
  if (!x3d::nodes::X3DInterfaceRegistry::nodeImplements(&viewport, x3d::nodes::InterfaceId::X3DViewportNode))
    return {};
  return ViewportFractions::fromClipBoundary(
      geombounds::getField<std::vector<float>>(viewport, "clipBoundary", {0, 1, 0, 1}));
}

int SceneExtractor::Impl::layerOrdinalOf(const PathKey &path) {
  int ordinal = 0;
  for (std::size_t i = 0; i + 1 < path.size(); ++i) {
    if (!layering::isLayerSet(path[i])) continue;
    const auto layers = geombounds::getField<layering::NodeList>(*path[i], "layers", {});
    for (std::size_t k = 0; k < layers.size(); ++k)
      if (layers[k].get() == path[i + 1]) {
        ordinal = static_cast<int>(k + 1);
        break;
      }
  }
  return ordinal;
}

void SceneExtractor::Impl::assignLayerScope(RenderItem &rec, const PathKey &path) {
  rec.renderedTexture = rendered::sceneOfPath(path);
  rec.layer = layerOrdinalOf(path);
  rec.viewport = ViewportFractions{};
  for (std::size_t i = 0; i < path.size(); ++i) {
    const X3DNode *n = path[i];
    if (i + 1 < path.size() &&
        x3d::nodes::X3DInterfaceRegistry::nodeImplements(n, x3d::nodes::InterfaceId::X3DViewportNode)) {
      rec.viewport = rec.viewport.nested(viewportFractionsOf(*n));
      itemStateDeps_.insert(n);
    }
    if (auto vp = geombounds::getNode(*n, "viewport");
        vp && x3d::nodes::X3DInterfaceRegistry::nodeImplements(
                  vp.get(), x3d::nodes::InterfaceId::X3DViewportNode)) {
      rec.viewport = rec.viewport.nested(viewportFractionsOf(*vp));
      itemStateDeps_.insert(vp.get());
    }
    // §36.4.3: a LayoutLayer's content is clipped to its layout rectangle.
    if (i + 1 < path.size() && n->nodeTypeName() == "LayoutLayer") {
      rec.clip = layoutLayerClip(*n, rec.viewport);
      layoutClips_[PathKey(path.begin(), path.begin() + static_cast<std::ptrdiff_t>(i) + 1)] =
          {rec.viewport, rec.clip};
    }
  }
}

ViewportFractions SceneExtractor::Impl::layoutLayerClip(const X3DNode &layer,
                                                  const ViewportFractions &region) const {
  const auto layout = layout::layoutOf(layer);
  if (!layout) return {};
  const auto &surface = viewIndex_ && &layer == ctx_.activeLayer() ? selectedSurface_ : ctx_.surface();
  const auto px = viewportRegion(region, surface.width, surface.height);
  const auto rect = layout::outermostRectangle(layout::LayoutParams::of(*layout),
                                               static_cast<float>(px.width),
                                               static_cast<float>(px.height));
  const auto unit = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
  return region.nested({unit(rect.left), unit(rect.right), unit(rect.bottom), unit(rect.top)});
}

const std::string & SceneExtractor::Impl::baseUrlOf(const X3DNode *n) const {
  const auto revision = ctx_.sceneTopologyRevision();
  if (baseLookup_.node != n || baseLookup_.revision != revision) {
    baseLookup_ = {n, revision, baseUrl_};
    for (const auto &[weak, base] : scene_.nodeBaseUrls)
      if (weak.lock().get() == n) { baseLookup_.base = base; break; }
  }
  return baseLookup_.base;
}

std::vector<LightDesc> SceneExtractor::Impl::collectTrackedLights() {
  lightDeps_.clear();
  if (!census_.lights) {
    lightDeps_.eye = eyeWorld();
    lightDeps_.up = upWorld();
    return {};
  }
  LightSystem ls = lightSystem();
  WalkBudget budget(kMaxGraphWalkVisits);
  auto out = ls.collect(scene_, ctx_.geoProjection(), budget,
                        eyeWorld(), &lightDeps_,
                       upWorld());
  dropCoveredLightSelections();
  return out;
}

void SceneExtractor::Impl::dropCoveredLightSelections() {
  auto &sels = lightDeps_.lodSelections;
  sels.erase(std::remove_if(sels.begin(), sels.end(), [&](const auto &sel) {
    return selectionPlacements_.count(sel.path) > 0;
  }), sels.end());
}

void SceneExtractor::Impl::pruneDeadNodeKeys() {
  const auto &live = ctx_.sceneNodes();
  auto prune = [&](auto &map) {
    for (auto it = map.begin(); it != map.end();)
      it = it->first && !live.count(it->first) ? map.erase(it) : std::next(it);
  };
  prune(skinBindings_);
  prune(handedCameras_);
  prune(handedFogs_);
  prune(handedBackgrounds_);
  prune(textureRefreshSeen_);
}

const std::pair<SFVec3f, SFVec3f> & SceneExtractor::Impl::passView(const X3DNode *layer) const {
  auto it = viewMemo_.find(layer);
  if (it == viewMemo_.end()) it = viewMemo_.emplace(layer, viewOf(layer)).first;
  return it->second;
}

std::pair<SFVec3f, SFVec3f> SceneExtractor::Impl::viewOf(const X3DNode *scope) const {
  if (rendered::isRenderedTexture(scope)) {
    const Mat4 toWorld = renderedCamera(scope).viewMatrix.inverse();
    return {toWorld.transformPoint(SFVec3f{0, 0, 0}),
            toWorld.transformDirection(SFVec3f{0, 1, 0})};
  }
  if (selectedEye_ && scope == ctx_.activeLayer())
    return {selectedEye_->position, selectedEye_->up};
  return {ctx_.cameraWorldPosition(scope), ctx_.cameraWorldUp(scope)};
}

const X3DNode * SceneExtractor::Impl::viewScopeOf(const PathKey &path) {
  if (const X3DNode *texture = rendered::sceneOfPath(path)) return texture;
  return layering::layerOfPath(path);
}

auto SceneExtractor::Impl::VisibilityInputs::of(const X3DNode *layer) const -> const View & {
  static const View kNone{};
  for (const auto &[l, v] : layers)
    if (l == layer) return v;
  return kNone;
}

bool SceneExtractor::Impl::VisibilityInputs::anyLimit() const {
  for (const auto &entry : layers)
    if (entry.second.limit > 0) return true;
  return false;
}

auto SceneExtractor::Impl::currentVisibilityInputs() const -> VisibilityInputs {
  VisibilityInputs inputs;
  const X3DNode *active = ctx_.activeLayer();
  for (const X3DNode *layer : ctx_.layerIndex().layers()) {
    VisibilityInputs::View v;
    const X3DNode *vp = ctx_.boundViewpoint(layer);
    if (vp)
      v.limit = geombounds::getField<float>(*vp, "farDistance", -1.0f);
    if (!(v.limit > 0))
      if (const X3DNode *ni = ctx_.boundNavigationInfo(layer))
        v.limit = geombounds::getField<float>(*ni, "visibilityLimit", 0.0f);
    if (v.limit > 0.0f && vp) {
      // Camera near/far are in Viewpoint coordinates. The hint compares world
      // distances, so it needs the same threshold in world units (§23.4.4).
      const auto pose = layer == active ? ctx_.boundViewpointWorldPose() : ctx_.worldOf(vp);
      const auto axis = pose.transformDirection({1, 0, 0});
      const float scale = std::hypot(axis.x, axis.y, axis.z);
      if (std::isfinite(scale) && scale > 0.0f) v.limit *= scale;
    }
    if (!(v.limit > 0.0f && std::isfinite(v.limit))) v.limit = 0.0f;
    v.eye = eyeWorld(layer);
    v.up = upWorld(layer);
    inputs.layers.emplace_back(layer, v);
  }
  return inputs;
}

bool SceneExtractor::Impl::isBeyondVisibilityLimit(const Mat4 &world, const VisibilityInputs &inputs,
                                             const PathKey &path) {
  // §23.4.4 visibilityLimit belongs to a layer's NavigationInfo; it does not
  // reach a RenderedTexture's scene.
  if (rendered::sceneOfPath(path)) return false;
  const auto &view = inputs.of(layering::layerOfPath(path));
  if (!(view.limit > 0)) return false;
  const SFVec3f origin = world.transformPoint(SFVec3f{0, 0, 0});
  // An origin-distance hint only: this does not test bounds or a frustum.
  const auto offset = vec3::sub(origin, view.eye);
  return std::hypot(offset.x, offset.y, offset.z) > view.limit;
}

auto SceneExtractor::Impl::localXfOf(const X3DNode *n, LocalXfCache &cache) const -> const LocalXf & {
  auto [it, inserted] = cache.try_emplace(n);
  auto &v = it->second;
  if (!inserted && v.valid) return v;
  if (inserted) {
    const auto kind = nodeKind(n);
    v.isXform = kind & kKindTransform;
    v.isBillboard = kind & kKindBillboard;
  }
  if (v.isBillboard)
    v.billboardAxis = geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0});
  v.local = v.isXform ? TransformSystem::localMatrix(n, ctx_.geoProjection()) : Mat4::identity();
  v.valid = true;
  return v;
}

Mat4 SceneExtractor::Impl::worldAlongPath(const PathKey &path, LocalXfCache &cache) const {
  Mat4 world = Mat4::identity();
  std::optional<std::pair<SFVec3f, SFVec3f>> view;
  // §36 layout frames are formed in the eye space of the path's layer.
  std::optional<layout::FrameWalker> walker;
  if ((!census_.valid || census_.scopedSelectionBlocked) &&
      std::any_of(path.begin(), path.end(), [](const X3DNode *n) { return layout::isLayoutFrame(n); }))
    walker.emplace(ctx_.cameraOf(layering::layerOfPath(path)),
                   viewIndex_ && viewScopeOf(path) == ctx_.activeLayer() ? selectedSurface_ : ctx_.surface());
  for (std::size_t i = 0; i < path.size(); ++i) {
    const X3DNode *node = path[i];
    const LocalXf &local = localXfOf(node, cache);
    if (local.isXform) world = world * local.local;
    if (local.isBillboard) {
      if (!view) view = std::make_pair(eyeWorld(path), upWorld(path));
      world = world * billboardLocalMatrix(world, view->first, view->second,
                                           local.billboardAxis);
    }
    if (walker) world = walker->enter(*node, world, i + 1 < path.size() ? path[i + 1] : nullptr);
  }
  return world;
}

bool SceneExtractor::Impl::hasExternalGeometryResolver() const {
  return bool(meshOptions_.externalGeometryResolver);
}

ExternalGeometryResult SceneExtractor::Impl::resolveExternalGeometry(const X3DNode *geom) {
  ExternalGeometryRequest request{geom, baseUrlOf(geom), {}};
  if (resourceResolver_)
    request.resourceResolver = [resolver = resourceResolver_](const ResourceRequest &r) {
      return (*resolver)(r);
    };
  ExternalGeometryResult result = meshOptions_.externalGeometryResolver(request);

  using Reason = ResourceDiagnostic::Reason;
  if (result.ready()) {
    if (result.mesh.empty()) {
      result = ExternalGeometryResult::pending();
    } else if (!PackedMeshView(result.mesh).valid()) {
      ResourceDiagnostic diagnostic = std::move(result.diagnostic);
      diagnostic.reason = Reason::Malformed;
      result = ExternalGeometryResult::failed(std::move(diagnostic));
    }
  }
  if (result.status == ExternalGeometryStatus::Pending)
    pendingGeometry_.insert(geom);
  else
    pendingGeometry_.erase(geom);

  if (result.status == ExternalGeometryStatus::Unsupported ||
      result.status == ExternalGeometryStatus::Failed) {
    ResourceDiagnostic &d = result.diagnostic;
    if (!d.present())
      d.reason = result.status == ExternalGeometryStatus::Unsupported
                     ? Reason::Unsupported : Reason::Unresolved;
    if (d.nodeType.empty()) d.nodeType = geom->nodeTypeName();
    if (d.nodeDEF.empty()) d.nodeDEF = geom->getDEF();
    if (d.sourceUrl.empty()) d.sourceUrl = request.baseUrl;
    if (d.field.empty() && geombounds::hasField(*geom, "url")) d.field = "url";
    if (d.url.empty() && d.field == "url") {
      const auto *field = findField(*geom, d.field);
      if (field && field->type == X3DFieldType::MFString) {
        const FieldRef<MFString> urls(*geom, *field);
        if (urls) {
          const auto nonempty = [](const std::string &url) { return !url.empty(); };
          const auto first = std::find_if(urls->begin(), urls->end(), nonempty);
          if (first != urls->end() && std::none_of(first + 1, urls->end(), nonempty))
            d.url = *first;
        }
      }
    }
    geometryDiagnostics_.insert_or_assign(geom, d);
  } else {
    geometryDiagnostics_.erase(geom);
  }
  if (!result.ready()) result.mesh = {};
  return result;
}

void SceneExtractor::Impl::countGeometryRefusal(const X3DNode *geom, ExternalGeometryStatus status) {
  if (status == ExternalGeometryStatus::Unsupported)
    ++skippedGeometry_[geom->nodeTypeName()];
  else if (status == ExternalGeometryStatus::Failed)
    ++failedGeometry_[geom->nodeTypeName()];
}

std::optional<ShaderProgramDesc> SceneExtractor::Impl::shaderFor(const X3DNode *appearance) {
  if (!appearance) return std::nullopt;
  auto &memo = shaderMemo_[appearance];
  if (memo.epoch != shaderEpoch_) {
    memo.epoch = shaderEpoch_;
    if (auto *system = ctx_.findSystem<ShaderSystem>())
      memo.program = system->select(appearance, ctx_).program;
    else
      memo.program = selectShader(appearance, scene_.authorFields.get(), meshOptions_.shaders).program;
  }
  // Texture fields resolve like material textures (memoized per url), on
  // every call so a texture still loading arrives on a later refresh.
  std::optional<ShaderProgramDesc> program = memo.program;
  if (program)
    for (auto &f : program->fields)
      if (!f.textures.empty())
        resolveTextures(f.textures);
  return program;
}

void SceneExtractor::Impl::rememberPendingMaterial(RenderItemId id) {
  const auto &rec = items_[id];
  auto pending = [](auto &&self, const std::vector<TextureRef> &textures) -> bool {
    return std::any_of(textures.begin(), textures.end(), [&](const TextureRef &texture) {
      return texture.resolvedPixels.pending() || texture.refreshPending ||
             self(self, texture.multiStages) || self(self, texture.cubeFaces) ||
             self(self, texture.tex3dSlices);
    });
  };
  bool unresolved = pending(pending, rec.material.textures);
  if (rec.material.backMaterial)
    unresolved = unresolved || pending(pending, rec.material.backMaterial->textures);
  if (rec.volume)
    unresolved = unresolved || pending(pending, rec.volume->textures);
  if (rec.shaderProgram)
    for (const auto &field : rec.shaderProgram->fields)
      unresolved = unresolved || pending(pending, field.textures);
  if (unresolved) pendingMaterials_.insert(id);
  else pendingMaterials_.erase(id);
}

bool SceneExtractor::Impl::maybeClipPlane(const X3DNode *n, const Mat4 &worldM, const PathKey &path) {
  if (!n || n->nodeTypeName() != "ClipPlane") return false;
  // Record even disabled planes and scopes without any renderable geometry.
  // Every USE path contributes its ancestor frames, never a first-path cache.
  scopedStateDeps_.insert(n);
  bool viewDependent = false;
  for (const X3DNode *ancestor : path) {
    const bool billboard = dynamic_cast<const x3d::nodes::Billboard *>(ancestor) != nullptr ||
                           layout::isLayoutFrame(ancestor);
    if (TransformSystem::isTransform(ancestor) || billboard) {
      scopedStateDeps_.insert(ancestor);
      if (auto origin = geombounds::getNode(*ancestor, "geoOrigin"))
        scopedStateDeps_.insert(origin.get());
    }
    viewDependent = viewDependent || billboard;
  }
  if (viewDependent) viewScopedFrames_.emplace(path, worldM);
  if (geombounds::getField<bool>(*n, "enabled", true)) {
    const SFVec4f local =
        geombounds::getField<SFVec4f>(*n, "plane", {0, 1, 0, 0});
    // A ClipPlane under a singular (zero-scale) frame clips nothing.
    if (const auto world = tryTransformPlane(worldM, local))
      activeClips_.push_back(ClipPlaneDesc{*world, n});
  }
  return true;
}

void SceneExtractor::Impl::walkExternalGeometry(const X3DNode &shape, const X3DNode *geom,
                                          const PathKey &path, const Mat4 &world,
                                          RenderDelta &delta, ExternalGeometryAnswers &answers) {
  if (!hasExternalGeometryResolver()) {
    countGeometryRefusal(geom, ExternalGeometryStatus::Unsupported);
    return;
  }

  // Resolve and validate once per node. Each placement uses the same answer.
  auto [it, first] = answers.try_emplace(geom);
  ExternalGeometryAnswer &answer = it->second;
  if (first) {
    auto result = resolveExternalGeometry(geom);
    answer.status = result.status;
    if (result.ready()) {
      answer.firstItem = emitPacked(shape, path, world, geom,
                                    std::make_shared<const PackedMesh>(std::move(result.mesh)),
                                    delta);
      return;
    }
  } else if (answer.status == ExternalGeometryStatus::Ready) {
    emitPacked(shape, path, world, geom, items_[answer.firstItem].geometry_ext.packed, delta);
    return;
  }
  rememberUnplacedGeometry(geom, path);
  countGeometryRefusal(geom, answer.status);
}

bool SceneExtractor::Impl::zeroScale(const X3DNode *n) {
  if (const auto *t = plainTransform(n)) return hasZeroScale(*t);
  if (!TransformSystem::isTransform(n) || !geombounds::hasField(*n, "scale")) return false;
  const SFVec3f s = geombounds::getField<SFVec3f>(*n, "scale", SFVec3f{1.0f, 1.0f, 1.0f});
  return s.x == 0.0f || s.y == 0.0f || s.z == 0.0f;
}

void SceneExtractor::Impl::walk(const X3DNode *n, const Mat4 &worldM, PathKey &path,
                          RenderDelta &delta, ExternalGeometryAnswers &externalAnswers,
                          SnapshotMemo *memo) {
  if (!n) return;
  // bound total node-visits so an acyclic fan-out ("doubling DAG") that
  // escapes the cycle/depth guards cannot emit per-path without limit.
  // On exhaustion spend() latches; the partial result is surfaced by
  // budgetExceeded().
  if (!walkBudget_.spend()) return;
  // Bound depth and reject ancestor back-edges to prevent stack exhaustion
  // even when the caller bypasses buildSceneGraph(). See ADR-0037.
  if (path.size() >= kMaxNestingDepth) return;
  for (const X3DNode *ancestor : path)
    if (ancestor == n) return; // n is its own ancestor: containment cycle.
  const auto &nodeType = typeid(*n);
  const auto *transform = plainTransform(n);
  const auto *shape = nodeType == typeid(x3d::nodes::Shape)
      ? &x3d::core::nodeCast<const nodes::Shape>(*n) : nullptr;
  // X3D 4.0 visibility: a node with visible=FALSE (and its subtree) is not displayed.
  const bool visible = transform ? transform->getVisible()
      : shape ? shape->getVisible() : geombounds::getField<bool>(*n, "visible", true);
  if (!visible) return;
  // §10.4.4: a zero scale component means child geometry is not displayed.
  const auto &scale = transform ? transform->getScale() : SFVec3f{1, 1, 1};
  if (scale.x == 0 || scale.y == 0 || scale.z == 0 ||
      (!transform && !shape && zeroScale(n))) {
    zeroScaled_.insert(n);
    return;
  }
  zeroScaled_.erase(n);
  const bool specialPlacement = !transform && !shape;
  // ScreenFontStyle supplies an eye-dependent frame even on a plain Shape.
  const bool mayUseScreenText = shape && shape->getGeometry() &&
      shape->getGeometry()->nodeTypeName() == "Text";
  Mat4 local;
  const Mat4 here = transform
      ? worldM * localMatrixOf(*transform)
      : shape && !mayUseScreenText ? worldM : placementFrame(n, worldM, path, local);
  path.push_back(n);
  if (const auto type = n->nodeTypeName();
      (type == "ReceiverPdu" || type == "SignalPdu" || type == "TransmitterPdu") &&
      disPduPathSet_.insert(path).second)
    disPduPaths_.push_back(path);

  // Cache the entry matrix (the world frame above this node) for O(subtree)
  // incremental re-walks. Keyed by node; the last-writer wins for a USE'd
  // interior node (a documented narrowing — incremental re-walk of a USE'd
  // grouping node resolves to its most-recently-walked placement; per-path
  // entry-matrix keying is the BACKLOG follow-up if a USE'd group ever animates
  // its children topology under two frames).
  entryMatrix_[n] = worldM;

  // RenderItem emission is anchored strictly on hasField("geometry") at a Shape
  // — exactly PickSystem::pickNode, not on DFS leafness.
  if (activeSkinHumanoid_ && recognizedGeometryType(n->nodeTypeName()) &&
      std::none_of(path.begin(), path.end() - 1, [](const X3DNode *ancestor) {
        return dynamic_cast<const x3d::nodes::Shape *>(ancestor) != nullptr;
      })) {
    // X3D §26.3.2 also permits geometry nodes directly in Humanoid.skin.
    MeshRef mesh = cachedRawMesh(n, nullptr);
    if (!mesh->indices.empty()) emit(*n, path, here, n, std::move(mesh), delta);
    else rememberUnplacedGeometry(n, path);
  } else if (specialPlacement && dynamic_cast<const x3d::nodes::GaussianSplats *>(n)) {
    // X3D 4.1: a GaussianSplats node is its own placement, with no Shape or
    // Appearance; its splats are a point mesh carrying MeshData::splats.
    itemStateDeps_.insert(n);
    MeshRef mesh = cachedRawMesh(n, nullptr);
    if (!mesh->indices.empty()) emit(*n, path, here, n, std::move(mesh), delta);
    else rememberUnplacedGeometry(n, path);
  } else if (specialPlacement && isVolumeData(n)) {
    // §41: a volume data node is its own placement; its mesh is the box of
    // its dimensions and RenderItem::volume carries the data and styles.
    itemStateDeps_.insert(n);
    MeshRef mesh = cachedRawMesh(n, nullptr);
    if (!mesh->indices.empty()) emit(*n, path, here, n, std::move(mesh), delta);
    else rememberUnplacedGeometry(n, path);
  }
  if (specialPlacement && dynamic_cast<const x3d::nodes::ParticleSystem *>(n)) {
    // §40: one placement per ParticleSystem. Its `geometry` is the template
    // each GEOMETRY particle copies, not a shape at the system's origin.
    itemStateDeps_.insert(n);
    const auto type = particleGeometryOf(geombounds::getField<std::string>(*n, "geometryType", "QUAD"));
    auto geometry = type == ParticleGeometry::Geometry ? geombounds::getNode(*n, "geometry") : nullptr;
    if (geometry) emit(*n, path, here, geometry.get(), cachedRawMesh(geometry.get(), nullptr), delta);
    else emit(*n, path, here, n, emptyMeshRef(), delta);
    // Emitters, physics models and ramps are parameters, not placements.
    path.pop_back();
    return;
  }
  if (shape || (specialPlacement && geombounds::hasField(*n, "geometry"))) {
    // Includes recognized-empty geometry: later revival must read current state.
    itemStateDeps_.insert(n);
    // A shape's geometry is an SFNode. RigidBody.geometry is an MFNode of
    // collidables, which are walked as children, not meshed here.
    SFNode geom;
    if (shape) geom = shape->getGeometry();
    else if (geombounds::readField(*n, "geometry", geom) != geombounds::FieldRead::Ok)
      geom.reset();
    if (geom) {
      bool recognized = false;
      // ADR-0045: build-once per distinct geometry node, not per placement.
      // §26.3.1: the nearest enclosing Segment's or Site's displacers
      // deform this geometry's points (when it uses that node's coord).
      MeshRef mesh = cachedRawMesh(geom.get(), &recognized,
                                   displacingCoordOwner(geom.get(), path), memo);
      if (!mesh->indices.empty()) {
        PrimitiveShape primitive;
        if (memo && shape && !activeSkinHumanoid_ && path.size() + 1 < kMaxNestingDepth &&
            primitive.read(*shape, *geom, scene_)) {
          emit(*n, path, here, geom.get(), std::move(mesh), delta, memo, &primitive);
          // Preserve the ordinary field order and partial-walk boundary.
          const X3DNode *children[] = {primitive.appearance, primitive.material, geom.get()};
          for (const auto *child : children)
            if (child && walkBudget_.spend()) entryMatrix_[child] = here;
          path.pop_back();
          return;
        }
        emit(*n, path, here, geom.get(), std::move(mesh), delta, memo);
      } else if (recognized) {
        rememberUnplacedGeometry(geom.get(), path);
      } else {
        walkExternalGeometry(*n, geom.get(), path, here, delta, externalAnswers);
      }
    }
  }

  // Scope ClipPlanes to subsequent siblings of an ordinary grouping node.
  const std::size_t clipMark = activeClips_.size();
  const auto visit = [&](const X3DNode *child, PlacementBranch branch) {
    if (branch == PlacementBranch::Selection)
      selectionPlacements_[path] = {child, nextDiscoveryOrder_++};
    if (branch == PlacementBranch::Child && maybeClipPlane(child, here, path)) return;
    const X3DNode *previousSkin = activeSkinHumanoid_;
    if (branch == PlacementBranch::Skin) activeSkinHumanoid_ = n;
    walk(child, here, path, delta, externalAnswers, memo);
    activeSkinHumanoid_ = previousSkin;
  };
  visitPlacementChildren(*n, here, path, std::cref(visit));
  activeClips_.resize(clipMark);
  path.pop_back();
}

Mat4 SceneExtractor::Impl::placementFrame(const X3DNode *n, const Mat4 &worldM,
                                    const PathKey &path, Mat4 &local) const {
  const bool transform = TransformSystem::isTransform(n);
  const bool billboard = dynamic_cast<const x3d::nodes::Billboard *>(n) != nullptr;
  local = transform
      ? TransformSystem::localMatrix(n, ctx_.geoProjection()) : Mat4::identity();
  if (billboard) {
    const SFVec3f axis = geombounds::getField<SFVec3f>(*n, "axisOfRotation", {0, 1, 0});
    local = billboardLocalMatrix(worldM, eyeWorld(path), upWorld(path), axis);
  }
  // §36 layout frames depend on everything above them on the path (enclosing
  // layouts and viewports), so compose this one from the root.
  if (layout::isLayoutFrame(n)) {
    PathKey through = path;
    through.push_back(n);
    LocalXfCache cache;
    const Mat4 here = worldAlongPath(through, cache);
    if (const auto inverse = worldM.tryInverse()) local = *inverse * here;
    return here;
  }
  return transform || billboard ? worldM * local : worldM;
}

void SceneExtractor::Impl::visitPlacementChildren(
    const X3DNode &n, const Mat4 &here, const PathKey &path,
    const PlacementVisitor &visit) const {
  const SFVec3f eye = hasNodeKind(&n, kKindLOD) ? eyeWorld(path) : SFVec3f{};
  visitPlacementChildren(n, here, path, eye, ctx_.forcedLodLevels(viewIndex_),
                         meshOptions_.emitCollisionProxies, scene_.expandedInlineScenes, visit);
}

void SceneExtractor::Impl::visitPlacementChildren(
    const X3DNode &n, const Mat4 &here, const PathKey &path, const SFVec3f &eye,
    const ForcedLodLevels &levels, bool emitCollisionProxies, const Scene::InlineScenes &inlines,
    const PlacementVisitor &visit) {
  const std::string type = n.nodeTypeName();
  const std::string_view t = type;
  if (t == "Switch" || t == "LOD") {
    auto child = traversedChild(n, here, eye, &levels, path);
    visit(child.get(), PlacementBranch::Selection);
    return;
  }

  if (t == "GeoLOD") {
    // children is the currently displayed tile set, populated by the view
    // system or the URL tile loader. The authored rootNode is not a second path.
    auto displayed = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
        n, "children", {});
    if (displayed.empty()) displayed = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
        n, "rootNode", {});
    std::unordered_set<const X3DNode *> walkedChildren;
    for (const auto &c : displayed)
      if (c && walkedChildren.insert(c.get()).second)
        visit(c.get(), PlacementBranch::Ordered);
    return;
  }

  if (t == "LayerSet") {
    const auto layers = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
        n, "layers", {});
    // §35.4.2: ordinal k >= 1 is the k-th entry of `layers` (0 is the content
    // outside the LayerSet). Entries absent from `order` are not rendered and
    // out-of-range ordinals are ignored. A repeated ordinal draws the layer
    // again: that is a second layers() entry, not a second set of placements.
    std::vector<const X3DNode *> walked;
    for (int ordinal : geombounds::getField<std::vector<int>>(n, "order", {0})) {
      if (ordinal < 1 || static_cast<std::size_t>(ordinal) > layers.size()) continue;
      const X3DNode *layer = layers[static_cast<std::size_t>(ordinal - 1)].get();
      if (!layer || std::find(walked.begin(), walked.end(), layer) != walked.end()) continue;
      walked.push_back(layer);
      visit(layer, PlacementBranch::Ordered);
    }
    return;
  }

  if (t == "HAnimHumanoid") {
    // X3D §26.3.2: reference lists are not visual placements.
    for (const auto &child : geombounds::getField<layering::NodeList>(n, "skeleton", {}))
      if (child) visit(child.get(), PlacementBranch::Ordered);
    for (const auto &child : geombounds::getField<layering::NodeList>(n, "skin", {}))
      if (child) visit(child.get(), PlacementBranch::Skin);
    return;
  }

  // Generic pass-through grouping recursion (Group/Transform/Anchor/Billboard/
  // Collision/StaticGroup/...): every SFNode + MFNode field slot. Gated to node
  // slots only (never metadata scalars); inputOnly slots have no getter.
  // A child listed twice (DEF + USE siblings) has one PathKey: one placement.
  // Skipping the repeat also keeps nested repeats from multiplying the walk.
  // Most placements have only a few children. Use the hash set for wider
  // nodes so duplicate detection stays linear in the number of children.
  std::array<const X3DNode *, 4> firstChildren;
  std::size_t childCount = 0;
  std::unordered_set<const X3DNode *> walkedChildren;
  const auto visitChild = [&](const FieldInfo &f, const SFNode &c) {
    if (!c) return;
    // §32.4.2: CADFace.shape accepts only Shape|LOD|Transform; a
    // non-conforming node in that slot is not part of the visual scene.
    if (t == "CADFace" && f.x3dName == "shape") {
      const std::string ct = c->nodeTypeName();
      if (ct != "Shape" && ct != "LOD" && ct != "Transform") return;
    }
    if (c->nodeTypeName() != "ClipPlane") {
      if (childCount < firstChildren.size()) {
        const auto end = firstChildren.begin() + childCount;
        if (std::find(firstChildren.begin(), end, c.get()) != end) return;
        firstChildren[childCount++] = c.get();
      } else {
        if (walkedChildren.empty())
          walkedChildren.insert(firstChildren.begin(), firstChildren.end());
        if (!walkedChildren.insert(c.get()).second) return;
      }
    }
    visit(c.get(), PlacementBranch::Child);
  };
  forEachInlineChild(inlines, n, visitChild);
  for (const auto &f : n.fields()) {
    if (f.type != X3DFieldType::SFNode && f.type != X3DFieldType::MFNode) continue;
    // §18.4.7: a RenderedTexture's scene is walked on its own (snapshot()).
    if (rendered::isSceneField(n, f)) continue;
    // Metadata references describe scene content; they are not placements.
    if (f.x3dName == "metadata" ||
        (t == "GeoMetadata" && f.x3dName == "data") ||
        (t == "MetadataSet" && f.x3dName == "value")) continue;
    // §23.4.2: Collision.proxy is collision-only geometry — never rendered.
    if (t == "Collision" && f.x3dName == "proxy") continue;
    // §37.4.11: a RigidBodyCollection and its children are not renderable,
    // nor is a CollisionSensor's collision space; a collidable is drawn
    // where the transformation hierarchy places it. With
    // emitCollisionProxies the collision geometry is emitted as proxies.
    if (t == "RigidBodyCollection" || t == "CollisionCollection" ||
        (t == "CollisionSensor" && f.x3dName == "collider")) {
      if (!emitCollisionProxies) continue;
    }
    // An outputOnly node field (a pick sensor's pickedGeometry) reports
    // nodes placed elsewhere.
    if (f.access == x3d::core::AccessType::OutputOnly) continue;
    // §38.3.2: a pick sensor's pickTarget names what it tests, which is drawn
    // where the scene places it, not under the sensor.
    if (f.x3dName == "pickTarget" && t.ends_with("PickSensor")) continue;
    // §22.4.2: a TransformSensor's targetObject is likewise tracked, not drawn.
    if (f.x3dName == "targetObject" && t == "TransformSensor") continue;
    // §9.4.3: a LoadSensor watches the url objects in its children; an Inline
    // there is drawn where the scene places it.
    if (f.x3dName == "children" && t == "LoadSensor") continue;
    // §35.4.3/§36.4.2: an X3DLayerNode or LayoutGroup `viewport` is the region
    // its content is drawn into, not content. emit() reads it from the path.
    if (f.x3dName == "viewport" && f.type == X3DFieldType::SFNode) continue;
    if (f.type == X3DFieldType::SFNode) {
      if (const FieldRef<SFNode> child(n, f); child) visitChild(f, *child);
    } else {
      if (const FieldRef<MFNode> children(n, f); children)
        for (const auto &child : *children) visitChild(f, child);
    }
  }
}

SceneExtractor::PathIndex::const_iterator
SceneExtractor::Impl::findPath(const PathKey &path, std::size_t hash) const {
  const auto [first, last] = index_.equal_range(hash);
  for (auto it = first; it != last; ++it)
    if (items_[it->second].path == path) return it;
  return index_.end();
}

RenderItemId SceneExtractor::Impl::internPath(const PathKey &path) {
  const auto hash = PathKeyHash{}(path);
  if (const auto it = findPath(path, hash); it != index_.end()) return it->second;
  const bool reuse = !freeIds_.empty();
  const auto id = reuse ? freeIds_.back() : static_cast<RenderItemId>(items_.size());
  if (!reuse) items_.emplace_back();
  try {
    items_[id].path = path;
    index_.emplace(hash, id);
  } catch (...) {
    if (!reuse) items_.pop_back();
    throw;
  }
  if (reuse) freeIds_.pop_back();
  for (const auto *node : path)
    if (hasNodeKind(node, kKindInline | kKindSwitch | kKindLOD))
      appendDep(scopedPaths_, node, id);
  return id;
}

void SceneExtractor::Impl::emit(const X3DNode &shape, const PathKey &path, const Mat4 &worldM,
                          const X3DNode *geom, MeshRef mesh, RenderDelta &delta,
                          SnapshotMemo *memo, const PrimitiveShape *primitive) {
  // Resolve the real material from the Shape's Appearance. A Shape with no
  // appearance => Unlit white (MaterialSystem's always-draws debug fallback).
  const auto *ordinaryShape = typeid(shape) == typeid(x3d::nodes::Shape)
      ? &x3d::core::nodeCast<const nodes::Shape>(shape) : nullptr;
  auto appearance = ordinaryShape ? ordinaryShape->getAppearance()
                                  : geombounds::getNode(shape, "appearance");
  MaterialDesc material = primitive ? primitive->descriptor()
      : memo ? memo->baseMaterial(appearance.get(), geom) : materialOf(appearance.get(), geom);
  // X3DShapeNode.castShadow (default TRUE) — carried for the shadow seam.
  const bool castShadow = ordinaryShape ? ordinaryShape->getCastShadow()
                                       : geombounds::getField<bool>(shape, "castShadow", true);

  // textures end-to-end. (1) BAKE the authored
  // TextureTransform (§18.4.10) into the mesh's texcoords — authored or default,
  // both are in UV space. (2) Attach the geometry-borne TextureCoordinateGenerator
  // descriptor (§18.4.8) to each material texture ref. (3) Thread the embedder's
  // TextureResolver onto each Url ref's resolvedPixels (Inline/Movie skipped).
  // (1) is per-appearance, not per-placement: the bake is a pure function of
  // (geometry content, TextureTransform params), so it is cached on that pair
  // and shared by every placement that agrees on both (ADR-0045). One geometry
  // USE'd under two different TextureTransforms legitimately yields two meshes.
  if (!primitive) {
    prepareMaterialTextures(material, geom, appearance.get());
    auto textureBake = planTextureCoordinateBake(*mesh, material, appearance.get());
    mesh = bakedMesh(geom, std::move(mesh), textureBake);
  }

  const bool beyond = isBeyondVisibilityLimit(worldM, visibility_, path);

  const RenderItemId id = internPath(path);
  RenderItem &rec = items_[id];
  rec.worldTransform = worldM;
  setItemMesh(id, geom, std::move(mesh));
  rec.material = std::move(material);
  rec.shaderProgram = primitive ? std::nullopt : shaderFor(appearance.get());
  rec.geometry_ext = Geometry{}; // A reused id may have held a packed payload.
  rec.volume = ordinaryShape ? nullptr : volumeFor(shape);
  rec.particles.reset();
  if (!ordinaryShape && dynamic_cast<const x3d::nodes::ParticleSystem *>(&shape))
    rec.particles = ParticleDesc{&shape, particleGeometryOf(geombounds::getField<std::string>(
                                             shape, "geometryType", "QUAD"))};
  rec.beyondVisibilityLimit = beyond;
  rec.castShadow = castShadow;
  // Plain Transform/Shape paths carry the default role, layer and viewport.
  if (!std::all_of(path.begin(), path.end(), [](const X3DNode *n) {
        const auto &type = typeid(*n);
        return type == typeid(x3d::nodes::Transform) || type == typeid(x3d::nodes::Shape);
      })) {
    rec.role = roleAlong(path);
    assignLayerScope(rec, path);
  }

  // attach the enabled ClipPlanes in scope at this placement.
  items_[id].clipPlanes = ClipPlaneList{};
  for (const ClipPlaneDesc &cp : activeClips_) items_[id].clipPlanes.push(cp);

  // tag this item with every light whose scope covers its PathKey.
  // Global lights always apply; scoped lights apply when their scopeRoot is
  // an ancestor (appears anywhere) on the item's path.
  tagLights(items_[id], path);
  tagLocalFog(items_[id], path);
  if (activeSkinHumanoid_) {
    rec.skin = RenderItem::SkinDesc{skinBinding(activeSkinHumanoid_),
                                    skinVersions_[activeSkinHumanoid_]};
    registerSkinDeps(activeSkinHumanoid_);
  } else {
    items_[id].skin.reset();
  }

  if (primitive) {
    buildReverseIndices(id, path, nullptr, nullptr);
    geomOwners_[geom].insert(geom);
    recordDep(geomDeps_, geom, id);
    if (primitive->appearance) {
      recordDep(materialDeps_, primitive->appearance, id);
      recordDep(materialDeps_, primitive->material, id);
    }
  } else {
    // A volume's styles and textures sit below the volume node.
    buildReverseIndices(id, path, geom, rec.volume ? &shape : appearance.get());
    rememberPendingMaterial(id);
  }
  delta.added.push_back(id);
}

std::shared_ptr<const VolumeDesc> SceneExtractor::Impl::volumeFor(const X3DNode &n) {
  auto desc = volumeDescOf(n);
  if (!desc) return nullptr;
  resolveTextures(desc->textures);
  return std::make_shared<const VolumeDesc>(std::move(*desc));
}

RenderItem::Role SceneExtractor::Impl::roleAlong(const PathKey &path) {
  for (const X3DNode *n : path)
    if (n && (dynamic_cast<const x3d::nodes::RigidBodyCollection *>(n) ||
              dynamic_cast<const x3d::nodes::CollisionCollection *>(n)))
      return RenderItem::Role::CollisionProxy;
  return RenderItem::Role::Visual;
}

RenderItemId SceneExtractor::Impl::emitPacked(const X3DNode &shape, const PathKey &path, const Mat4 &worldM,
                                        const X3DNode *geom, PackedMeshRef packed, RenderDelta &delta) {
  auto appearance = geombounds::getNode(shape, "appearance");
  MaterialDesc material = materialOf(appearance.get(), geom);
  const bool castShadow = geombounds::getField<bool>(shape, "castShadow", true);
  prepareMaterialTextures(material, geom, appearance.get());

  const RenderItemId id = internPath(path);
  RenderItem &rec = items_[id];
  rec.worldTransform = worldM;
  rec.geometry = GeomId{geom, geometryVersion(geom)};
  rec.material = std::move(material);
  rec.shaderProgram = shaderFor(appearance.get());
  rec.mesh = emptyMeshRef(); // Packed items retain the never-null AoS channel.
  items_[id].publication.reset();
  rec.geometry_ext.kind = Geometry::Kind::Packed;
  rec.geometry_ext.packed = std::move(packed);
  // A reused id may have held an AoS placement's volume / particle / skin state.
  rec.volume.reset();
  rec.particles.reset();
  rec.skin.reset();
  rec.beyondVisibilityLimit = isBeyondVisibilityLimit(worldM, visibility_, path);
  rec.castShadow = castShadow;
  rec.role = roleAlong(path);
  assignLayerScope(rec, path);
  // attach the enabled ClipPlanes in scope at this placement.
  items_[id].clipPlanes = ClipPlaneList{};
  for (const ClipPlaneDesc &cp : activeClips_) items_[id].clipPlanes.push(cp);
  tagLights(items_[id], path);
  tagLocalFog(items_[id], path);
  buildReverseIndices(id, path, geom, appearance.get());
  rememberPendingMaterial(id);
  delta.added.push_back(id);
  return id;
}

void SceneExtractor::Impl::tagLights(RenderItem &rec, const PathKey &path) {
  if (selectionTags_) rec.lights = selectionTags_->lights;
  else lightsAlong(path, rec.lights);
}

void SceneExtractor::Impl::lightsAlong(const PathKey &path, std::vector<std::size_t> &indices) const {
  indices.clear();
  for (std::size_t i = 0; i < lights_.size(); ++i)
    if (lightApplies(lights_[i], path)) indices.push_back(i);
}

void SceneExtractor::Impl::tagLocalFog(RenderItem &rec, const PathKey &path) {
  rec.localFog = selectionTags_ ? selectionTags_->localFog
                                : localFogAlong(path, rec.renderedTexture != nullptr);
}

int SceneExtractor::Impl::localFogAlong(const PathKey &path, bool inRenderedScene) const {
  int localFog = -1;
  std::size_t bestDepth = 0; // length of the winning scopePath.
  for (std::size_t i = 0; i < localFogs_.size(); ++i) {
    const LocalFogDesc &F = localFogs_[i];
    if (!F.scopePath.empty()) {
      const std::size_t depth = F.scopePath.size();
      if (depth <= path.size() && depth >= bestDepth &&
          std::equal(F.scopePath.begin(), F.scopePath.end(), path.begin())) {
        bestDepth = depth;
        localFog = static_cast<int>(i);
      }
    } else if (localFog < 0 && !inRenderedScene) {
      // Scene-wide root LocalFog: applies unless a scoped one overrides.
      bestDepth = 0;
      localFog = static_cast<int>(i);
    }
  }
  return localFog;
}

void SceneExtractor::Impl::registerGeometryOwners(const X3DNode *geom, const PathKey &path) {
  forEachGeometrySource(geom, path, [&](const X3DNode *source) {
    geomOwners_[source].insert(geom);
  });
}

void SceneExtractor::Impl::rememberUnplacedGeometry(const X3DNode *geom, const PathKey &path) {
  registerGeometryOwners(geom, path);
  if (unplacedPaths_.insert(path).second)
    unplacedGeometry_[geom].push_back({nextDiscoveryOrder_++, path, activeClips_, activeSkinHumanoid_});
}

void SceneExtractor::Impl::buildReverseIndices(RenderItemId id, const PathKey &path,
                                         const X3DNode *geom, const X3DNode *appearance) {
  deltaSources_.clear();
  // transformDeps: every Transform ANCESTOR on this item's path. A change on any
  // of them re-accumulates this item's worldTransform.
  for (const X3DNode *anc : path) {
    if (typeid(*anc) == typeid(x3d::nodes::Transform)) {
      recordDep(transformDeps_, anc, id);
      continue;
    }
    const auto kind = nodeKind(anc);
    const bool billboard = (kind & kKindBillboard) != 0;
    if ((kind & kKindTransform) || billboard) {
      recordDep(transformDeps_, anc, id);
      if (auto origin = geombounds::getNode(*anc, "geoOrigin"))
        recordDep(transformDeps_, origin.get(), id);
    }
    if (billboard || layout::isLayoutFrame(anc)) {
      if (depRetire_) viewDependentItems_.erase(id);
      else viewDependentItems_.insert(id);
    }
  }

  // geomDeps: the geometry node itself and its direct content child-nodes
  // (Coordinate/Normal/Color/TextureCoordinate/...). classifyDirty marks a
  // content change on the node that OWNS the field — e.g. Coordinate.point
  // lands DirtyField on the Coordinate, not the parent IndexedFaceSet — so
  // without the child registration a `point` animation would never reach this
  // RenderItem. Owner resolution is many-to-many: one Coordinate may feed,
  // for example, both a TriangleSet and an IndexedLineSet.
  if (geom) {
    forEachGeometrySource(geom, path, [&](const X3DNode *source) {
      if (!depRetire_) geomOwners_[source].insert(geom); // retired by refreshSelectionScoped
      recordDep(geomDeps_, source, id);
    });
    // Geometry-owned coordinate generators/mappings are consumed by
    // materials.
    if (auto tc = geombounds::getNode(*geom, "texCoord")) {
      std::unordered_set<const X3DNode *> seen;
      collectMaterialSubtree(tc.get(), id, seen);
    }
  }

  // materialDeps: every appearance-subtree node reachable from the Shape
  // (appearance, material, textures, textureProperties). classifyDirty marks
  // a Material/Appearance field change only on the owning node — which sits
  // BELOW the Shape and is neither a path ancestor nor the renderable leaf —
  // so the material channel is dead without this subtree-keyed index.
  if (appearance) {
    std::unordered_set<const X3DNode *> seen;
    collectMaterialSubtree(appearance, id, seen);
  }
}

void SceneExtractor::Impl::appendDep(DepMap &m, const X3DNode *n, RenderItemId id) {
  auto [it, inserted] = m.try_emplace(n, 1, id);
  auto &v = it->second;
  // Avoid duplicate ids for the same node (e.g. a Transform appearing twice
  // on a path is impossible, but a defensive de-dup keeps deltas clean).
  if (!inserted && v.back() != id)
    v.push_back(id);
}

void SceneExtractor::Impl::recordDep(DepMap &m, const X3DNode *n, RenderItemId id) {
  if (depRetire_) (*depRetire_)[&m][n].insert(id);
  else appendDep(m, n, id);
}

void SceneExtractor::Impl::collectMaterialSubtree(const X3DNode *n, RenderItemId id,
                                            std::unordered_set<const X3DNode *> &seen) {
  if (!n || !seen.insert(n).second)
    return;
  recordDep(materialDeps_, n, id);
  const auto type = n->nodeTypeName();
  if ((!items_[id].mesh->isGlyphMesh || !items_[id].mesh->texcoordSets.empty()) &&
      (type == "TextureTransform" || type == "MultiTextureTransform" ||
       type == "TextureTransform2D" || type == "TextureTransformMatrix3D"))
    recordDep(geomDeps_, n, id);
  forEachChildNode(*n,
                   [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
                     collectMaterialSubtree(c.get(), id, seen);
                   });
  // §31 shader author fields hold nodes too (texture uniforms), so an edit
  // inside one refreshes the program like any appearance-subtree edit.
  if (const auto *store = scene_.authorFields.get())
    for (const FieldInfo &f : store->authorFields(*n)) {
      const std::any v = store->getValue(*n, f.x3dName);
      if (const auto *c = std::any_cast<SFNode>(&v))
        collectMaterialSubtree(c->get(), id, seen);
      else if (const auto *m = std::any_cast<MFNode>(&v))
        for (const auto &c : *m) collectMaterialSubtree(c.get(), id, seen);
    }
}

const X3DNode * SceneExtractor::Impl::displacingCoordOwner(const X3DNode *geom, const PathKey &path) {
  for (auto it = path.rbegin(); it != path.rend(); ++it) {
    const std::string type = (*it)->nodeTypeName();
    if (type != "HAnimSegment" && type != "HAnimSite") continue;
    auto coord = geombounds::getNode(**it, "coord");
    return coord && coord == geombounds::getNode(*geom, "coord") ? *it : nullptr;
  }
  return nullptr;
}

std::string SceneExtractor::Impl::textureBakeKey(const std::vector<TextureCoordinateBake> &plan) {
  std::string k;
  k.reserve(plan.size() * (sizeof(std::size_t) + 7 * sizeof(float) + 1));
  const auto put = [&k](const auto &value) {
    k.append(reinterpret_cast<const char *>(&value), sizeof(value));
  };
  for (const auto &[source, p] : plan) {
    put(source);
    for (float v : {p.centerS, p.centerT, p.rotation, p.scaleS, p.scaleT,
                    p.translationS, p.translationT})
      put(v);
    k.push_back(p.hasMatrix ? '\1' : '\0');
    if (p.hasMatrix)
      for (float v : p.matrix) put(v);
  }
  return k;
}

// The raw mesh identity stays fixed for versioning and texture bakes. An
// unfinished mesh is private to the extractor until its first publication.
struct SceneExtractor::Impl::MeshPublication {
  MeshRef published;
  std::shared_ptr<MeshData> pendingNormals;
  float crease = 0.0f;

  MeshRef finish(const MeshRef &raw) {
    if (!published) {
      if (pendingNormals) {
        if (pendingNormals->texcoords.empty())
          mesh_detail::generateDefaultTexCoords(*pendingNormals);
        mesh_detail::creaseSmoothNormals(*pendingNormals, pendingNormals->sourceCoordIndex, crease);
        published = std::move(pendingNormals);
      } else {
        published = std::make_shared<const MeshData>(*raw);
      }
    }
    return published;
  }
};

MeshRef SceneExtractor::Impl::cachedRawMesh(const X3DNode *geom, bool *recognized,
                                      const X3DNode *segment, SnapshotMemo *memo) {
  auto build = [&](const X3DNode *owner) -> RawMeshEntry {
    if (dynamic_cast<const x3d::nodes::Text *>(geom)) {
      TextLayoutResult layout;
      text_detail::GlyphDependencies glyphs;
      // TextSystem sends the §15.4.2 layout outputs from the same layout.
      MeshData built = buildTextMesh(*geom, meshOptions_.fontMetrics, &layout, &glyphs,
                                    meshOptions_.fontShaper);
      if (!glyphs.atlases.empty())
        glyphAtlasDeps_.emplace(geom, std::move(glyphs.atlases));
      if (built.atlas) {
        auto revision = glyphAtlasRevisions_.find(*built.atlas);
        if (revision != glyphAtlasRevisions_.end()) built.atlasRevision = revision->second;
      }
      return {std::make_shared<const MeshData>(std::move(built)), true, glyphs.pending};
    }

    MeshBuildOptions options = meshOptions_;
    options.hanimCoordOwner = owner;
    if (auto set = nurbsSetOf_.find(geom); set != nurbsSetOf_.end())
      options.nurbsSet = set->second;
    bool recognized = false;
    float crease = 0.0f;
    MeshData built = mesh_detail::buildMesh(geom, ctx_.geoProjection(), options, &recognized,
                                            memo && !owner ? &crease : nullptr);
    if (crease > 0.0f) {
      auto slot = std::make_shared<MeshPublication>();
      slot->pendingNormals = std::make_shared<MeshData>(std::move(built));
      slot->crease = crease;
      return {slot->pendingNormals, recognized, false, slot};
    }
    return {std::make_shared<const MeshData>(std::move(built)), recognized};
  };
  if (segment) {
    auto key = std::make_pair(geom, segment);
    auto sit = displacedMeshCache_.find(key);
    if (sit == displacedMeshCache_.end())
      sit = displacedMeshCache_.emplace(key, build(segment)).first;
    if (sit->second.mesh && sit->second.mesh->droppedForSize) sizeDropped_.insert(geom);
    if (recognized) *recognized = sit->second.recognized;
    return sit->second.mesh;
  }
  auto it = rawMeshCache_.find(geom);
  if (it == rawMeshCache_.end()) {
    const auto key = memo ? SnapshotMemo::keyOf(*geom) : std::nullopt;
    RawMeshEntry entry;
    if (key) {
      auto &entries = memo->primitives;
      if (const auto cached = entries.find(*key); cached != entries.end()) {
        entry = cached->second;
        entry.publication = std::make_shared<MeshPublication>();
      } else {
        entry = build(nullptr);
        if (entries.size() < SnapshotMemo::maxEntries) entries.emplace(*key, entry);
      }
    } else if (const auto hash = memo && !nurbsSetOf_.count(geom)
                                     ? geometry_content::hash(*geom)
                                     : std::nullopt) {
      // Equal geometry (PROTO instances, Inline copies) shares one mesh. A
      // later write evicts only the written node's entry and rebuilds it.
      auto &contents = memo->contents;
      auto [hit, end] = contents.equal_range(*hash);
      while (hit != end && !geometry_content::equal(*hit->second.node, *geom)) ++hit;
      if (hit != end) {
        entry = hit->second.entry;
      } else {
        entry = build(nullptr);
        contents.emplace(*hash, SnapshotMemo::Built{geom, entry});
      }
    } else {
      entry = build(nullptr);
    }
    // Every geometry keeps its own version, dependencies and eviction key.
    it = rawMeshCache_.emplace(geom, std::move(entry)).first;
  }
  if (it->second.pendingGlyphs) pendingGeometry_.insert(geom);
  if (it->second.mesh && it->second.mesh->droppedForSize) sizeDropped_.insert(geom);
  if (recognized) *recognized = it->second.recognized;
  return it->second.mesh;
}

bool SceneExtractor::Impl::setItemMesh(RenderItemId id, const X3DNode *geom, MeshRef mesh) {
  auto &rec = items_[id];
  // Version and bake keys always refer to the internal mesh. Reading an
  // item must never cause a later refresh to advertise a geometry change.
  const GeomId geometry{geom, meshContentVersion(geom, mesh)};
  const bool changed = rec.geometry != geometry;
  rec.geometry = geometry;
  rec.publication.reset();
  auto raw = rawMeshCache_.find(geom);
  if (raw != rawMeshCache_.end() && raw->second.mesh == mesh && raw->second.publication) {
    const auto &slot = raw->second.publication;
    if (slot->published) mesh = slot->published;
    else rec.publication = slot;
  }
  rec.mesh = std::move(mesh);
  return changed;
}

const RenderItem &SceneExtractor::item(RenderItemId id) const {
  auto &rec = impl_->items_.at(id);
  if (rec.publication) {
    // The source node may have changed or its cache entry been evicted.
    rec.mesh = rec.publication->finish(rec.mesh);
    rec.publication.reset();
  }
  return rec;
}

MeshRef SceneExtractor::Impl::bakedMesh(const X3DNode *geom, MeshRef raw,
                                  const std::vector<TextureCoordinateBake> &plan) {
  if (plan.empty()) return raw;
  auto &variants = bakedMeshCache_[geom][raw.get()];
  auto key = textureBakeKey(plan);
  auto it = variants.find(key);
  if (it == variants.end()) {
    // A baked variant needs the final normals and UVs before any raw item read.
    const auto entry = rawMeshCache_.find(geom);
    if (entry != rawMeshCache_.end() && entry->second.mesh == raw &&
        entry->second.publication && entry->second.publication->pendingNormals)
      entry->second.publication->finish(raw);
    MeshData baked = *raw; // the one deliberate copy: one per distinct bake.
    bakeTextureCoordinates(baked, plan);
    it = variants.emplace(std::move(key),
                          std::make_shared<const MeshData>(std::move(baked))).first;
  }
  return it->second;
}

void SceneExtractor::Impl::evictMeshCache(const X3DNode *geom) {
  rawMeshCache_.erase(geom);
  glyphAtlasDeps_.erase(geom);
  pendingGeometry_.erase(geom);
  {
    auto lo = displacedMeshCache_.lower_bound({geom, nullptr});
    auto hi = lo;
    while (hi != displacedMeshCache_.end() && hi->first.first == geom) ++hi;
    displacedMeshCache_.erase(lo, hi);
  }
  bakedMeshCache_.erase(geom);
  meshContentVersions_.erase(geom);
}

std::uint32_t SceneExtractor::Impl::geometryVersion(const X3DNode *geom) {
  return geomVersions_.try_emplace(geom, geomVersionFloor_).first->second;
}

std::uint32_t SceneExtractor::Impl::advanceGeometryVersion(const X3DNode *geom) {
  auto &version = geomVersions_.try_emplace(geom, geomVersionFloor_).first->second;
  if (version == std::numeric_limits<std::uint32_t>::max())
    throw std::overflow_error("geometry content identity exhausted; take a full snapshot");
  return ++version;
}

std::uint32_t SceneExtractor::Impl::meshContentVersion(const X3DNode *geom, const MeshRef &mesh) {
  auto &versions = meshContentVersions_[geom];
  auto found = versions.find(mesh.get());
  if (found != versions.end()) return found->second;
  const auto version = versions.empty() ? geometryVersion(geom)
                                        : advanceGeometryVersion(geom);
  versions.emplace(mesh.get(), version);
  return version;
}

void SceneExtractor::Impl::setTextureBase(TextureRef &ref) const {
  const auto origin = scene_.nodeBaseUrls.find(ref.sourceNode);
  ref.baseUrl = origin == scene_.nodeBaseUrls.end() ? baseUrl_ : origin->second;
  for (auto &stage : ref.multiStages) setTextureBase(stage);
  for (auto &face : ref.cubeFaces) setTextureBase(face);
  for (auto &slice : ref.tex3dSlices) setTextureBase(slice);
}

void SceneExtractor::Impl::prepareMaterialTextures(MaterialDesc &material, const X3DNode *geom,
                                             const X3DNode *appearance) {
  for (auto *side = &material; side; side = side->backMaterial.get()) {
    if (side->textures.empty()) continue;
    enrichTextureRefs(side->textures, geom, appearance, material.point.sprite);
    resolveTextures(side->textures);
  }
}

void SceneExtractor::Impl::resolveTextures(std::vector<TextureRef> &refs) {
  if (refs.empty()) return;
  configureTextureRefresh();
  for (auto &ref : refs) setTextureBase(ref);
  applyTextureRefresh(refs);
  resolveTextureRefs(refs, textureResolver_, &textureMemo_, textureResolverWithBase_,
                     &staleTextures_, ctx_.findSystem<UrlRefreshSystem>());
  recordTextureLoads(refs);
}

void SceneExtractor::Impl::configureTextureRefresh() const {
  if (textureResolverWithBase_ ||
      (textureResolver_ && !textureResolver_.target<NullTextureDecoder>()))
    if (auto *refresh = ctx_.findSystem<UrlRefreshSystem>())
      refresh->enableTextureDecodeFeedback();
}

void SceneExtractor::Impl::applyTextureRefresh(std::vector<TextureRef> &refs) const {
  const auto *refresh = ctx_.findSystem<UrlRefreshSystem>();
  if (!refresh || refresh->revision() == 0) return;
  for (TextureRef &ref : refs) {
    applyTextureRefresh(ref.multiStages);
    applyTextureRefresh(ref.cubeFaces);
    applyTextureRefresh(ref.tex3dSlices);
    const auto node = ref.sourceNode.lock();
    if (!node) continue;
    ref.refreshGeneration = refresh->generation(node.get());
    if (ref.refreshGeneration == 0) {
      textureRefreshSeen_.erase(node.get());
      continue;
    }
    auto &seen = textureRefreshSeen_[node.get()];
    if (seen == ref.refreshGeneration) continue;
    seen = ref.refreshGeneration;
    for (const std::string &url : ref.url) {
      const auto key = textureMemoKey(url, ref, static_cast<bool>(textureResolverWithBase_));
      const auto hit = textureMemo_.find(key);
      if (hit == textureMemo_.end()) continue;
      staleTextures_[key] = std::move(hit->second);
      textureMemo_.erase(hit);
    }
  }
}

void SceneExtractor::Impl::recordTextureLoads(const std::vector<TextureRef> &refs) const {
  for (const TextureRef &ref : refs) {
    recordTextureLoads(ref.multiStages);
    recordTextureLoads(ref.cubeFaces);
    recordTextureLoads(ref.tex3dSlices);
    auto node = ref.sourceNode.lock();
    if (node)
      if (auto *refresh = ctx_.findSystem<UrlRefreshSystem>())
        refresh->reportTextureDecode(node.get(), ref.resolvedUrl,
                                     ref.resolvedPixels.pending() || ref.refreshPending,
                                     ctx_.now());
    if (!ref.resolvedPixels.ready() || !node ||
        (!dynamic_cast<const x3d::nodes::ImageTexture *>(node.get()) &&
                  !dynamic_cast<const x3d::nodes::ImageTexture3D *>(node.get())))
      continue;
    ReportedLoad &last = reportedLoads_[node.get()];
    // An expired owner means the address now names a different node.
    if (!last.node.expired() && last.node.lock() == node &&
        last.pixels.lock() == ref.resolvedPixels.pixels)
      continue;
    last = {node, ref.resolvedPixels.pixels};
    textureLoads_.push_back({node, ref.resolvedPixels.pixels});
  }
}

} // namespace x3d::runtime::extract
