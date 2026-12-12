// SceneExtractor.cpp — out-of-line definitions for SceneExtractor.hpp.
// Scene-to-RenderItem extraction.

#include "SceneExtractor.hpp"
#include "SceneExtractorDetail.hpp"
#include "Billboard.hpp"
#include "FieldRead.hpp"
#include "GeoMetadataSummary.hpp"
#include "InlineRuntimeSystem.hpp"
#include "LocalFogSystem.hpp"
#include "MaterialSystem.hpp"
#include "NodeKind.hpp"
#include "PackedMeshView.hpp"
#include "ParticleSystemSim.hpp"
#include "RenderedTextureSystem.hpp"
#include "ShaderExtract.hpp"
#include "ShaderSystem.hpp"
#include "TextExtract.hpp"
#include "TextSystem.hpp"
#include "TransformSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "Volume.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/Appearance.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/Cone.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/GeoMetadata.hpp"
#include "x3d/nodes/GeoOrigin.hpp"
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/HAnimJoint.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/Material.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Sound.hpp"
#include "x3d/nodes/SpatialSound.hpp"
#include "x3d/nodes/Sphere.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TextureBackground.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"

#include <algorithm>
#include <any>
#include <array>
#include <bit>
#include <cmath>
#include <cstring>
#include <iterator>
#include <limits>
#include <set>
#include <span>
#include <stdexcept>
#include <string_view>

namespace x3d::runtime::extract {
namespace {
// Only the exact generated Transform has these fixed field accessors.
const x3d::nodes::Transform *plainTransform(const X3DNode *n) {
  return typeid(*n) == typeid(x3d::nodes::Transform)
      ? &x3d::core::nodeCast<const x3d::nodes::Transform>(*n) : nullptr;
}

bool hasZeroScale(const x3d::nodes::Transform &t) {
  const auto &s = t.getScale();
  return s.x == 0 || s.y == 0 || s.z == 0;
}

Mat4 localMatrixOf(const x3d::nodes::Transform &t) {
  return transformMatrix(t.getTranslation(), t.getRotation(), t.getScale(),
                         t.getCenter(), t.getScaleOrientation());
}
} // namespace

bool projectorApplies(const ProjectorDesc &p, const RenderItem &item) {
  // §18.4.7: a projector lights only the scene (main or RenderedTexture) it is in.
  if (p.renderedScene != item.renderedTexture) return false;
  if (p.global || !p.scopeRoot) return true;
  return p.scopePath.size() <= item.path.size() &&
      std::equal(p.scopePath.begin(), p.scopePath.end(), item.path.begin());
}

bool lightApplies(const LightDesc &L, const PathKey &path) {
  // §18.4.7: lights in a RenderedTexture's scene light only that scene.
  if (rendered::sceneOfPath(L.path) != rendered::sceneOfPath(path)) return false;
  // §35: a light illuminates only its own layer, global or not.
  if (L.node && layering::layerOfPath(L.path.empty() ? PathKey{L.node} : L.path) !=
                    layering::layerOfPath(path))
    return false;
  // §17.2.1.2: a root-level light has no enclosing group and is scene-wide.
  if (L.global || !L.scopeRoot) return true;
  // Match the complete enclosing placement, not only its node identity: USE
  // instances of one group can have differently transformed lights.
  return L.scopePath.size() <= path.size() &&
         std::equal(L.scopePath.begin(), L.scopePath.end(), path.begin());
}

bool lightApplies(const LightDesc &L, const RenderItem &item) {
  return lightApplies(L, item.path);
}

bool environmentLightApplies(const EnvironmentLightDesc &L, const RenderItem &item) {
  if (L.renderedScene != item.renderedTexture) return false;
  if (L.global || !L.scopeRoot) return true;
  return L.scopePath.size() <= item.path.size() &&
         std::equal(L.scopePath.begin(), L.scopePath.end(), item.path.begin());
}

bool GeoMetadataDesc::appliesToScene() const { return data.empty(); }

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

void SceneExtractor::invalidateGlyphs(GlyphAtlasId atlas) {
  ++impl_->glyphAtlasRevisions_[atlas];
  impl_->invalidatedGlyphAtlases_.insert(atlas);
  if (auto *text = context().findSystem<TextSystem>()) text->invalidate();
}

void SceneExtractor::invalidateText() {
  impl_->textInvalidated_ = true;
  if (auto *text = context().findSystem<TextSystem>()) text->invalidate();
}

RenderDelta SceneExtractor::fullSnapshot() { return impl_->fullSnapshot(); }

RenderDelta SceneExtractor::delta() { return impl_->finished(impl_->deltaWalk()); }

std::size_t SceneExtractor::itemCount() const { return impl_->items_.size(); }

const MeshBuildOptions &SceneExtractor::meshOptions() const { return impl_->meshOptions_; }

const std::vector<RenderItemId> &SceneExtractor::transformDepsOf(const X3DNode *n) const {
  return Impl::depsOf(impl_->transformDeps_, n);
}

const std::vector<RenderItemId> &SceneExtractor::geomDepsOf(const X3DNode *n) const {
  return Impl::depsOf(impl_->geomDeps_, n);
}

const std::vector<RenderItemId> &SceneExtractor::materialDepsOf(const X3DNode *n) const {
  return Impl::depsOf(impl_->materialDeps_, n);
}

const std::vector<std::size_t> &SceneExtractor::lightsOf(RenderItemId id) const {
  return impl_->items_.at(id).lights;
}

const std::vector<LightDesc> &SceneExtractor::snapshotLights() const { return impl_->lights_; }

std::shared_ptr<const LightFrame> SceneExtractor::lightFrame() { return impl_->lightFrame(); }

const std::vector<LocalFogDesc> &SceneExtractor::snapshotLocalFogs() const {
  return impl_->localFogs_;
}

const X3DExecutionContext &SceneExtractor::context() const { return impl_->ctx_; }
const Scene &SceneExtractor::scene() const { return impl_->scene_; }

CameraDesc SceneExtractor::camera() const { return camera(context().activeLayer()); }
CameraDesc SceneExtractor::camera(const X3DNode *layer) const {
  return Impl::handOut(context().cameraOf(layer), impl_->handedCameras_[layer]);
}

std::vector<LightDesc> SceneExtractor::lights() const { return lights(nullptr); }
std::vector<LightDesc> SceneExtractor::lights(const X3DNode *texture) const {
  return impl_->lights(texture);
}

std::vector<ProjectorDesc> SceneExtractor::projectors() { return impl_->projectors(); }

std::vector<EnvironmentLightDesc> SceneExtractor::environmentLights() {
  return impl_->environmentLights();
}

FogDesc SceneExtractor::fog() const { return fog(context().activeLayer()); }
FogDesc SceneExtractor::fog(const X3DNode *layer) const {
  return Impl::handOut(impl_->currentFog(layer), impl_->handedFogs_[layer]);
}

std::vector<RenderedTextureDesc> SceneExtractor::renderedTextures() const {
  return impl_->renderedTextures();
}

std::vector<GeneratedCubeMapDesc> SceneExtractor::generatedCubeMaps() {
  return impl_->generatedCubeMaps();
}

CameraDesc SceneExtractor::renderedCamera(const X3DNode *texture) const {
  return impl_->renderedCamera(texture);
}

std::vector<BoundingBoxDisplayDesc> SceneExtractor::boundingBoxDisplays() const {
  return impl_->boundingBoxDisplays();
}

const std::map<std::string, int> &SceneExtractor::skippedGeometryCounts() const {
  return impl_->skippedGeometry_;
}

const std::map<std::string, int> &SceneExtractor::failedGeometryCounts() const {
  return impl_->failedGeometry_;
}

const std::unordered_map<const X3DNode *, ResourceDiagnostic> &
SceneExtractor::geometryDiagnostics() const {
  return impl_->geometryDiagnostics_;
}

bool SceneExtractor::budgetExceeded() const { return impl_->budgetExceeded(); }

std::size_t SceneExtractor::droppedForSize() const { return impl_->sizeDropped_.size(); }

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

void SceneExtractor::Impl::reaccumulateWorld(RenderItemId id, LocalXfCache &cache) {
  items_[id].worldTransform = worldAlongPath(items_[id].path, cache);
}

struct SceneExtractor::Impl::SnapshotMemo {
  // Only these exact generated types have all their mesh inputs in the key.
  // The snapshot uses the same tessellation options and vertex cap throughout.
  // Use float bits so signed zeros keep their original mesh representation.
  using Key = std::array<std::uint32_t, 5>;
  static constexpr std::size_t maxEntries = 256;
  std::map<Key, RawMeshEntry> primitives;
  std::map<std::pair<const X3DNode *, const X3DNode *>, MaterialDesc> materials;

  static std::optional<Key> keyOf(const X3DNode &node) {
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

  MaterialDesc baseMaterial(const X3DNode *appearance, const X3DNode *geometry) {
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
};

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
    if (!app) return true;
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
           (!scene.authorFields || scene.authorFields->entryCount() == 0);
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
    items_.clear();
    index_.clear();
    scopedPaths_.clear();
    freeIds_.clear();
  }
  transformDeps_.clear();
  viewDependentItems_.clear();
  selectionPlacements_.clear();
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
  LocalFogSystem lfs;
  lfs.renderedEye = [this](const X3DNode *texture) { return eyeWorld(texture); };
  lfs.forcedLodLevels = &ctx_.forcedLodLevels();
  if (census_.localFogs)
    localFogs_ = lfs.collect(scene_, ctx_.geoProjection(), fogBudget,
                             eyeWorld(),
                             &scopedStateDeps_);
  else
    localFogs_.clear();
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
  if (!snapped_) liveIds_.reserve(delta.added.size());
  // Each placement is announced once even if two walk branches reach its path.
  std::erase_if(delta.added, [&](RenderItemId id) { return !liveIds_.insert(id).second; });
  dropCoveredLightSelections();
  if (!retainPaths) {
    // A selection walk (retainPaths) runs inside delta(), which compares the
    // camera / background / fog against the previous delta's baseline after
    // the walk; only a full baseline replaces those values here.
    publishedLights_ = lights_;
    deltaCamera_ = ctx_.cameraOf(ctx_.activeLayer());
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

RenderDelta SceneExtractor::Impl::finished(RenderDelta d) const {
  d.truncated = budgetExceeded() || !sizeDropped_.empty();
  return d;
}

void SceneExtractor::Impl::classifyDeltaSources(const std::vector<const X3DNode *> &nodes) {
  deltaSources_.resize(nodes.size());
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto *n = nodes[i];
    auto &source = deltaSources_[i];
    if (source.node == n) continue;
    if (!(dirtyFlags_[i] & (DirtyField | DirtyLocalTransform | DirtyWorldTransform))) continue;
    const auto kind = nodeKind(n);
    // A loose event endpoint can disappear without changing scene topology.
    // Only retain identity across ticks for a node owned by the scene.
    source.node = ctx_.sceneNodes().contains(n) ? n : nullptr;
    source.plain = plainTransform(n);
    source.geoOrigin = kind & kKindGeoOrigin;
    source.localFrame = kind & (kKindTransform | kKindBillboard);
    source.geometry = geomOwners_.contains(n) || geomDeps_.contains(n);
    source.material = materialDeps_.contains(n);
    // These descriptors have no independent RenderDelta update channel.
    source.replacementFlags = scopedStateDeps_.contains(n)
        ? DirtyLocalTransform | DirtyWorldTransform | DirtyField : DirtyNone;
    if (itemStateDeps_.contains(n) || (kind & (kKindHAnimHumanoid | kKindNurbsSet)))
      source.replacementFlags |= DirtyField;
    source.transformFlags = DirtyNone;
    if (transformDeps_.contains(n)) {
      source.transformFlags = DirtyLocalTransform | DirtyWorldTransform;
      if (kind & (kKindBillboard | kKindGeoOrigin)) source.transformFlags |= DirtyField;
    }
  }
}

void SceneExtractor::Impl::indexWorldSources() {
  worldSources_.clear();
  worldSourcesRevision_ = ctx_.transformStructureRevision();
  const auto &roots = ctx_.sceneRoots();
  if (ctx_.sceneNodes().size() > meshOptions_.maxWalkVisits ||
      !scene_.protoPeerNodes.empty() || !scene_.expandedInlineScenes.empty() ||
      !ctx_.inlineScenes().empty() ||
      !std::equal(roots.begin(), roots.end(), scene_.rootNodes.begin(), scene_.rootNodes.end(),
                  [](const auto *a, const auto &b) { return a == b.get(); }))
    return;

  // The context stores only the first world frame for each transform. Count
  // *all* incoming references, including inactive, invisible and non-visual
  // paths which the geometry walk never entered. Only a chain of unique
  // plain Transform/Group placements can borrow its last Transform's frame.
  std::unordered_set<const X3DNode *> seen, shared;
  seen.insert(roots.begin(), roots.end());
  if (seen.size() != roots.size()) return;
  for (const auto *parent : ctx_.sceneNodes()) {
    bool complete = true;
    meshOptions_.budget.check("delta");
    forEachChildNode(*parent, [&](const FieldInfo &, const SFNode &child) {
      // The membership walk can stop at the nesting limit. A partial
      // census cannot rule out a second edge from outside the index.
      if (!ctx_.sceneNodes().contains(child.get())) complete = false;
      else if (!seen.insert(child.get()).second) shared.insert(child.get());
    });
    if (!complete) return;
  }

  worldSources_.resize(items_.size());
  for (RenderItemId id : liveIds_) {
    const auto &path = items_[id].path;
    if (viewDependentItems_.contains(id) || path.empty() || path.size() > kMaxNestingDepth ||
        typeid(*path.back()) != typeid(nodes::Shape)) continue;
    const X3DNode *frame = nullptr;
    for (const auto *ancestor : std::span(path).first(path.size() - 1)) {
      const auto &type = typeid(*ancestor);
      if (!ctx_.sceneNodes().contains(ancestor) || shared.contains(ancestor) ||
          (type != typeid(nodes::Transform) && type != typeid(nodes::Group))) {
        frame = nullptr;
        break;
      }
      if (type == typeid(nodes::Transform)) frame = ancestor;
    }
    worldSources_[id] = frame;
  }
}

RenderDelta SceneExtractor::Impl::deltaWalk() {
  meshOptions_.budget.check("delta");
  // The live fields and paths can already differ from the last completed
  // tick. Wait for derived state before reading them through the baseline.
  if (ctx_.hasPendingFieldChanges()) return {};
  const ViewScope view(*this);
  // No baseline yet — a full snapshot is the baseline (see contract above).
  if (!snapped_) return fullSnapshot();

  const auto revision = ctx_.sceneTopologyRevision();
  const bool structural = topologyRevision_ != revision;
  const std::uint64_t gen = ctx_.tickGeneration();
  if (gen == lastDeltaGen_) {
    if (structural) return replacementSnapshot();
    RenderDelta delta;
    if (invalidatedGlyphAtlases_.empty() && !textInvalidated_) return delta;
    std::unordered_map<const X3DNode *, GeometryChange> changes;
    appendAtlasInvalidations(changes);
    appendTextInvalidation(changes);
    LocalXfCache localXf;
    for (const auto &[geom, change] : changes)
      refreshGeometry(geom, change, delta, localXf);
    updateLiveGeometry(delta);
    return delta;
  }

  // The dirty set covers only the latest tick. When a tick this extractor
  // never read had changes, they are gone: replace the baseline so the
  // published state and the extractor's own records are current again.
  if (ctx_.droppedDirtyGeneration() > lastDeltaGen_) return replacementSnapshot();

  // A node-reference change can invalidate stored paths and
  // reverse dependencies, including pointers to already-destroyed nodes.
  // Inspect flags without dereferencing those nodes, before any incremental
  // traversal. Only a verified append can consume a DirtyChildren mark.
  const auto &dirty = ctx_.dirtyTracker();
  const auto &nodes = dirty.changedNodes();
  dirtyFlags_.clear();
  for (const auto *n : nodes) {
    const unsigned f = dirty.flags(n);
    if ((f & DirtyChildren) &&
        (!structural || n != ctx_.placementEdit_.parent ||
         !ctx_.placementEdit_.firstChild || (f & DirtyField)))
      return replacementSnapshot();
    dirtyFlags_.push_back(f);
  }
  RenderDelta delta;
  if (structural && !refreshStructureScoped(delta)) return replacementSnapshot();
  // Check descriptor changes and zero-scale transitions (§10.4.4) before
  // consuming the baseline. These require a replacement snapshot.
  LocalXfCache &localXf = deltaLocalXf_;
  classifyDeltaSources(nodes);
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto &source = deltaSources_[i];
    const auto *n = nodes[i];
    const unsigned f = dirtyFlags_[i];
    if (f & source.replacementFlags) return replacementSnapshot();
    if (f & DirtyLocalTransform) {
      const bool zero = source.plain ? hasZeroScale(*source.plain) : zeroScale(n);
      if (zero != zeroScaled_.contains(n)) return replacementSnapshot();
    }
    if (!localXf.empty() && (f & (DirtyLocalTransform | DirtyField))) {
      if (source.geoOrigin) localXf.clear();
      else if (source.localFrame) {
        if (auto it = localXf.find(n); it != localXf.end()) it->second.valid = false;
      }
    }
  }

  // Selection is per placement; a node's level_changed announcement
  // cannot describe every USE path. Retain even empty selections and compare
  // their current per-path choice before consuming this tick's baseline.
  bool selectionChanged = false;
  std::vector<PathKey> changedSelections;
  for (const auto &[path, previous] : selectionPlacements_) {
    auto selected = traversedChild(*path.back(), worldAlongPath(path, localXf),
                                   eyeWorld(path), &ctx_.forcedLodLevels(), path);
    if (selected.get() != previous) {
      if (structural) return replacementSnapshot();
      selectionChanged = true;
      changedSelections.push_back(path);
    }
  }

  // Clip planes below a Billboard also depend on the tracked eye/up, which
  // need not dirty any scene node. Compare only those recorded scope paths;
  // per-item transform updates cannot publish a changed world-plane equation.
  for (const auto &[path, previous] : viewScopedFrames_)
    if (worldAlongPath(path, localXf).m != previous.m)
      return replacementSnapshot();

  // A LayoutLayer's clip rectangle follows its Layout fields and, for PIXEL
  // units, the surface size; RenderItem.clip has no narrow update channel.
  for (const auto &[path, recorded] : layoutClips_)
    if (!(layoutLayerClip(*path.back(), recorded.region) == recorded.clip))
      return replacementSnapshot();

  // This optional item descriptor has no narrow RenderDelta update channel.
  // Check current values before consuming the baseline: only an actual hint
  // change requires remove-before-add replacement (not every camera tick).
  const auto visibility = currentVisibilityInputs();
  LocalXfCache visibilityFrames;
  if (visibilityHintsChanged(visibility, visibilityFrames))
    return replacementSnapshot();
  visibility_ = visibility;

  lastDeltaGen_ = gen;
  ++shaderEpoch_; // a refreshed Appearance re-selects once per delta.
  const auto changedSkins = syncSkinChanges();

  // fresh node-visit budget for this tick's incremental re-walks (a dirty
  // subtree can also be a wide acyclic fan-out).
  walkBudget_ = WalkBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  sizeDropped_.clear();

  std::unordered_set<RenderItemId> materialSeen;

  // A dormant (deselected, still cached) geometry whose source changed must
  // not be reselected with its old bytes or GeomId.
  if (!dormantGeometry_.empty())
    for (const X3DNode *n : dirty.changedNodes()) {
      if (!(dirty.flags(n) & DirtyField)) continue;
      auto owners = dormantOwners_.find(n);
      if (owners == dormantOwners_.end()) continue;
      for (const X3DNode *geom : owners->second)
        if (dormantGeometry_.erase(geom)) {
          evictMeshCache(geom);
          advanceGeometryVersion(geom);
        }
    }

  // A source (Coordinate/Normal/Color/...) may feed several geometry nodes,
  // and several sources of one geometry may change in the same tick. Resolve
  // the complete owner set first: each owner's cache is evicted exactly once.
  std::unordered_map<const X3DNode *, GeometryChange> dirtyGeometry;
  for (std::size_t i = 0; i < nodes.size(); ++i) {
    if (!(dirtyFlags_[i] & DirtyField) || !deltaSources_[i].geometry) continue;
    const auto *n = nodes[i];
    auto owners = geomOwners_.find(n);
    if (owners != geomOwners_.end())
      for (const auto *geom : owners->second) dirtyGeometry[geom].sources.insert(n);
    for (RenderItemId id : depsOf(geomDeps_, n))
      dirtyGeometry[items_[id].geometry.node].items.insert(id);
  }
  for (const auto *geom : pendingGeometry_) {
    auto &change = dirtyGeometry[geom];
    change.sources.insert(geom);
    const auto &ids = depsOf(geomDeps_, geom);
    change.items.insert(ids.begin(), ids.end());
  }
  appendAtlasInvalidations(dirtyGeometry);
  appendTextInvalidation(dirtyGeometry);
  for (const auto &[geom, change] : dirtyGeometry)
    refreshGeometry(geom, change, delta, localXf);
  std::unordered_set<RenderItemId> geometrySeen(delta.updatedGeometry.begin(),
                                                delta.updatedGeometry.end());

  // Geometry refresh can create new dense IDs. Each slot records the last
  // tick that published its transform, including for overlapping subtrees.
  transformGeneration_.resize(items_.size());
  // A previously empty geometry can have acquired its first placement and
  // reverse dependencies during refreshGeometry above.
  if (deltaSources_.size() != nodes.size()) classifyDeltaSources(nodes);
  // Dependent placements often share a prefix. Reuse its accumulated matrices
  // in publication order, comparing the full prefix so USE paths stay distinct.
  std::span<const X3DNode *const> previousPath;
  std::vector<Mat4> prefixWorld;
  const auto updateWorld = [&](RenderItemId id) {
    const auto *frame = id < worldSources_.size() ? worldSources_[id] : nullptr;
    if (frame && (dirty.flags(frame) & DirtyWorldTransform)) {
      items_[id].worldTransform = ctx_.worldTransform(frame);
      return;
    }
    if (viewDependentItems_.contains(id)) {
      reaccumulateWorld(id, localXf);
      return;
    }
    auto &item = items_[id];
    std::span<const X3DNode *const> path = item.path;
    // A Shape contributes no local matrix. Sibling Shapes can reuse the
    // entire parent frame without adding their leaves to the local cache.
    if (!TransformSystem::isTransform(path.back()))
      path = path.first(path.size() - 1);
    const auto mismatch = std::mismatch(path.begin(), path.end(),
                                        previousPath.begin(), previousPath.end());
    const std::size_t shared = mismatch.first - path.begin();
    prefixWorld.resize(shared);
    Mat4 world = shared ? prefixWorld.back() : Mat4::identity();
    for (std::size_t i = shared; i < path.size(); ++i) {
      const auto &local = localXfOf(path[i], localXf);
      if (local.isXform) world = world * local.local;
      prefixWorld.push_back(world);
    }
    item.worldTransform = world;
    previousPath = path;
  };

  for (std::size_t i = 0; i < nodes.size(); ++i) {
    const auto *n = nodes[i];
    const unsigned f = dirtyFlags_[i];

    // transform: re-accumulate worldM along each dependent's PathKey
    if ((f & deltaSources_[i].transformFlags) && delta.updatedTransform.size() < items_.size()) {
      if (delta.updatedTransform.empty()) {
        // Build the optional source array on the first substantial animation
        // batch. Static snapshots and sparse selection ticks need no index.
        if (nodes.size() >= 8 && worldSourcesRevision_ != ctx_.transformStructureRevision())
          indexWorldSources();
        if (worldSourcesRevision_ != ctx_.transformStructureRevision()) worldSources_.clear();
        delta.updatedTransform.reserve(std::min(nodes.size(), items_.size()));
      }
      for (RenderItemId id : depsOf(transformDeps_, n)) {
        // Dedup the re-accumulation itself: propagate() flags every node in a
        // dirtied subtree, so the same item is reached via several dirty
        // ancestors — but its full-path world matrix only needs computing once.
        if (transformGeneration_[id] != gen) {
          transformGeneration_[id] = gen;
          updateWorld(id);
          delta.updatedTransform.push_back(id);
        }
      }
    }

    // appearance-subtree change => re-read MaterialDesc
    if ((f & DirtyField) && deltaSources_[i].material) {
      const auto &dependentItems = depsOf(materialDeps_, n);
      for (RenderItemId id : dependentItems) {
        if (!materialSeen.insert(id).second) continue;
        refreshMaterial(id, delta, geometrySeen);
        delta.updatedMaterial.push_back(id);
      }
    }
  }

  const auto pendingMaterials = pendingMaterials_;
  for (RenderItemId id : pendingMaterials) {
    if (!liveIds_.count(id) || !materialSeen.insert(id).second) continue;
    refreshMaterial(id, delta, geometrySeen);
    delta.updatedMaterial.push_back(id);
  }

  // Geometry refresh can replace many records. Build membership indices once,
  // after those replacements, without changing publication order.
  const std::unordered_set<RenderItemId> geometryRemoved(
      delta.removed.begin(), delta.removed.end());
  const std::unordered_set<RenderItemId> geometryAdded(
      delta.added.begin(), delta.added.end());

  // Billboards depend on the tracked eye/up as well as scene fields. A camera
  // change does not dirty a scene node, so compare the affected placements
  // directly. Stable views retain both mesh payloads and transform uploads.
  for (RenderItemId id : viewDependentItems_) {
    if (!liveIds_.count(id) || transformGeneration_[id] == gen ||
        geometryRemoved.count(id))
      continue;
    Mat4 world = worldAlongPath(items_[id].path, localXf);
    if (world.m != items_[id].worldTransform.m) {
      items_[id].worldTransform = world;
      delta.updatedTransform.push_back(id);
    }
  }

  if (!changedSkins.empty()) {
    for (RenderItemId id = 0; id < items_.size(); ++id) {
      if (geometryRemoved.count(id) || geometryAdded.count(id))
        continue;
      if (!liveIds_.count(id)) continue;
      auto &rec = items_[id];
      if (!rec.skin || !rec.skin->binding) continue;
      const X3DNode *humanoid = rec.skin->binding->humanoid;
      if (changedSkins.count(humanoid)) {
        rec.skin->binding = skinBinding(humanoid);
        rec.skin->poseVersion = skinVersions_[humanoid];
        delta.updatedSkinPose.push_back(id);
      }
    }
  }

  if (selectionChanged && !refreshSelectionScoped(delta, std::move(changedSelections)))
    refreshSelection(delta);

  // Compare the complete rendered light state, including disabled-to-enabled
  // transitions and world-space fields. Unrelated animation needs no light walk.
  // Dependencies come from the light collection itself, so lights in subtrees
  // the geometry walk skips (visible=FALSE, Collision.proxy, GeoLOD rootNode)
  // and viewer-driven LOD choices there are covered too.
  bool lightDirty = selectionChanged || (lightDeps_.viewDependent &&
      (lightDeps_.eye != eyeWorld() ||
       lightDeps_.up != upWorld()));
  // Bounds-only dirtiness (BoundsSystem flags every ancestor of anything
  // that moves) cannot move, enable or reselect a light; only field,
  // transform, child and selection changes on a dependency can.
  if (!lightDeps_.nodes.empty())
    for (const X3DNode *n : dirty.changedNodes())
      if ((dirty.flags(n) & ~unsigned(DirtyBounds)) && lightDeps_.nodes.count(n)) {
        lightDirty = true;
        break;
      }
  for (std::size_t i = 0; !lightDirty && i < lightDeps_.lodSelections.size(); ++i) {
    const auto &sel = lightDeps_.lodSelections[i];
    lightDirty = traversedChild(*sel.path.back(), worldAlongPath(sel.path, localXf),
                                eyeWorld(sel.path), &ctx_.forcedLodLevels(), sel.path).get() != sel.selected;
  }
  if (lightDirty) {
    auto current = selectionChanged ? lights_ : collectTrackedLights();
    delta.lightsChanged = publishedLights_ != current;
    publishedLights_ = std::move(current);
  }
  // Exact: each flag says the navigation layer's value differs from the one
  // the previous delta() or fullSnapshot() saw.
  {
    const CameraDesc cam = ctx_.cameraOf(ctx_.activeLayer());
    delta.cameraChanged = !deltaCamera_ || !cam.sameValue(*deltaCamera_);
    deltaCamera_ = cam;
  }
  const std::uint64_t bgRevision = refreshBackground();
  delta.backgroundChanged = bgRevision != deltaBackgroundRevision_;
  deltaBackgroundRevision_ = bgRevision;
  {
    const FogDesc fog = currentFog(ctx_.activeLayer());
    delta.fogChanged = !deltaFog_ || !fog.sameValue(*deltaFog_);
    deltaFog_ = fog;
  }
  updateLiveGeometry(delta);
  topologyRevision_ = revision;
  // Re-tag scopes only when the published light state changed (lightDirty
  // above compared it against the light dependencies) or a light was
  // written. Re-collecting every tick re-tagged every live item, which
  // dominated idle ticks of any lit scene.
  bool refreshLights = delta.lightsChanged;
  if (census_.lights && !refreshLights)
    refreshLights = std::any_of(dirty.changedNodes().begin(), dirty.changedNodes().end(),
                                [](const X3DNode *n) { return hasNodeKind(n, kKindLight); });
  if (refreshLights) {
    WalkBudget lightBudget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
    lights_ = lightSystem().collect(scene_, ctx_.geoProjection(), lightBudget,
                                  eyeWorld(), nullptr,
                                  upWorld());
    collectTruncated_ = lightBudget.tripped;
    for (RenderItemId id : liveIds_) tagLights(items_[id], items_[id].path);
  }
  if (refreshLights || selectionChanged)
    lightFrameDirty_ = true;
  if (liveIds_.size() == items_.size() && delta.added.empty()) return delta;
  const std::unordered_set<RenderItemId> added(delta.added.begin(), delta.added.end());
  for (auto *updates : {&delta.updatedTransform, &delta.updatedGeometry,
                       &delta.updatedMaterial, &delta.updatedSkinPose})
    updates->erase(std::remove_if(updates->begin(), updates->end(), [&](RenderItemId id) {
      return !liveIds_.count(id) || added.count(id);
    }), updates->end());
  return delta;
}

std::vector<TextureLoad> SceneExtractor::takeTextureLoads() {
  std::vector<TextureLoad> out;
  out.swap(impl_->textureLoads_);
  return out;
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

// A smooth mesh can use the same source-order pass as authored skin normals.
// Reject splits (including signed zeros) and coordinates outside the binding.
static std::vector<SFVec3f> gatherSkinNormals(const MeshData &mesh, std::size_t count) {
  std::vector<SFVec3f> normals(count);
  std::vector<bool> seen(count);
  for (std::size_t i = 0; i < mesh.normals.size(); ++i) {
    const auto coord = mesh.sourceCoordIndex[i];
    if (coord >= count) return {};
    if (seen[coord] && std::memcmp(&normals[coord], &mesh.normals[i], sizeof(SFVec3f)) != 0)
      return {};
    normals[coord] = mesh.normals[i];
    seen[coord] = true;
  }
  return normals;
}

MeshData SceneExtractor::deformedMesh(RenderItemId id) const {
  const RenderItem &rec = item(id);
  const auto &mesh = *rec.mesh;
  MeshData out = mesh;
  if (!rec.skin) return out;
  const auto &binding = *rec.skin->binding;
  if (binding.empty()) return out;
  const auto pose = hanim::evaluatePose(binding, context().geoProjection());
  const bool authored = !binding.bindNormals.empty() &&
                        mesh.sourceNormalIndex.size() == mesh.positions.size();
  const bool skinNormals = mesh.normals.size() == mesh.positions.size() &&
                           mesh.sourceCoordIndex.size() == mesh.positions.size() &&
                           (authored || mesh.hasNormals);
  const std::vector<SFVec3f> *sourceNormals = nullptr;
  const auto count = binding.bindPositions.size();
  if (skinNormals && count < mesh.normals.size()) {
    if (authored) {
      if (binding.bindNormals.size() == count && mesh.sourceNormalIndex == mesh.sourceCoordIndex)
        sourceNormals = &binding.bindNormals;
    } else if (auto raw = impl_->rawMeshCache_.find(rec.geometry.node);
               raw != impl_->rawMeshCache_.end() && raw->second.mesh == rec.mesh) {
      // Derived only from this immutable mesh. Eviction drops both together.
      auto &cached = raw->second.skinNormals;
      if (!cached)
        cached = std::make_shared<const std::vector<SFVec3f>>(gatherSkinNormals(mesh, count));
      if (cached->size() == count) sourceNormals = cached.get();
    }
  }
  std::vector<SFVec3f> positions, normals;
  if (sourceNormals) normals = *sourceNormals;
  hanim::detail::deformSources(binding, pose, positions, sourceNormals ? &normals : nullptr);
  for (std::size_t i = 0; i < out.positions.size() && i < mesh.sourceCoordIndex.size(); ++i) {
    const auto coord = mesh.sourceCoordIndex[i];
    if (coord >= positions.size()) continue;
    out.positions[i] = positions[coord];
    if (sourceNormals) out.normals[i] = normals[coord];
  }
  // Remaining corner normals follow the influences of the corner's
  // coordinate, even when two corners share a normal (ADR-0055).
  if (skinNormals && !sourceNormals) {
    std::vector<Mat4> inversePalette;
    inversePalette.reserve(pose.palette.size());
    for (const auto &matrix : pose.palette) inversePalette.push_back(matrix.inverse());
    for (std::size_t i = 0; i < out.normals.size(); ++i) {
      if (authored && mesh.sourceNormalIndex[i] < binding.bindNormals.size())
        out.normals[i] = hanim::detail::deformCornerNormal(
            binding, inversePalette, mesh.sourceCoordIndex[i], mesh.sourceNormalIndex[i]);
      else
        out.normals[i] = hanim::detail::deformNormalWithCoordinate(
            binding, inversePalette, mesh.sourceCoordIndex[i], mesh.normals[i]);
    }
  }
  // Tangents (X3D 4.1) follow the surface: skinned by the palette itself,
  // keeping the authored bitangent sign in w.
  if (out.hasTangents && mesh.sourceCoordIndex.size() == out.tangents.size()) {
    for (std::size_t i = 0; i < out.tangents.size(); ++i) {
      const SFVec4f &t = mesh.tangents[i];
      const SFVec3f d = hanim::detail::deformTangentWithCoordinate(
          binding, pose.palette, mesh.sourceCoordIndex[i], SFVec3f{t.x, t.y, t.z});
      out.tangents[i] = SFVec4f{d.x, d.y, d.z, t.w};
    }
  }
  return out;
}

Mat4 SceneExtractor::entryMatrixOf(const X3DNode *n) const {
  auto it = impl_->entryMatrix_.find(n);
  return it == impl_->entryMatrix_.end() ? Mat4::identity() : it->second;
}

std::shared_ptr<const LightFrame> SceneExtractor::Impl::lightFrame() {
  if (lightFrame_ && !lightFrameDirty_) return lightFrame_;
  lightFrameDirty_ = false;
  auto frame = std::make_shared<LightFrame>();
  frame->lights = lights_;
  frame->setOf.assign(items_.size(), LightFrame::kNoSet);
  std::map<std::vector<std::uint32_t>, std::uint32_t> index;
  for (RenderItemId id = 0; id < items_.size(); ++id) {
    if (!liveIds_.count(id)) continue;
    std::vector<std::uint32_t> set;
    set.reserve(items_[id].lights.size());
    for (std::size_t li : items_[id].lights) set.push_back(static_cast<std::uint32_t>(li));
    auto [it, inserted] =
        index.try_emplace(std::move(set), static_cast<std::uint32_t>(frame->sets.size()));
    if (inserted) frame->sets.push_back(it->first);
    frame->setOf[id] = it->second;
  }
  if (lightFrame_ && lightFrame_->lights == frame->lights &&
      lightFrame_->sets == frame->sets && lightFrame_->setOf == frame->setOf)
    return lightFrame_;
  frame->revision = ++lightFrameRevision_;
  lightFrame_ = std::move(frame);
  return lightFrame_;
}

std::vector<LightDesc> SceneExtractor::Impl::lights(const X3DNode *renderedTexture) const {
  LightSystem ls = lightSystem();
  std::vector<LightDesc> out = ls.collect(scene_, ctx_.geoProjection(), eyeWorld(),
                                          upWorld());
  out.erase(std::remove_if(out.begin(), out.end(), [&](const LightDesc &light) {
    return rendered::sceneOfPath(light.path) != renderedTexture;
  }), out.end());
  return out;
}

std::vector<ProjectorDesc> SceneExtractor::Impl::projectors() {
  LightSystem ls = lightSystem();
  WalkBudget budget(meshOptions_.maxWalkVisits);
  std::vector<ProjectorDesc> out = ls.collectProjectors(
      scene_, ctx_.geoProjection(), budget, eyeWorld(),
      upWorld());
  for (ProjectorDesc &p : out) {
    std::vector<TextureRef> refs{std::move(p.texture)};
    resolveTextures(refs);
    recordTextureLoads(refs); // ImageTexture width/height -> aspectRatio output
    p.texture = std::move(refs.front());
    if (p.texture.resolvedPixels.ready()) {
      const TexturePixels &px = *p.texture.resolvedPixels.pixels;
      if (px.width > 0 && px.height > 0) {
        p.aspectRatio = static_cast<float>(px.width) / static_cast<float>(px.height);
        p.updateProjection();
      }
    }
  }
  return out;
}

std::vector<EnvironmentLightDesc> SceneExtractor::Impl::environmentLights() {
  LightSystem ls = lightSystem();
  WalkBudget budget(meshOptions_.maxWalkVisits);
  std::vector<EnvironmentLightDesc> out = ls.collectEnvironmentLights(
      scene_, ctx_.geoProjection(), budget, eyeWorld(), upWorld());
  for (EnvironmentLightDesc &L : out) {
    std::vector<TextureRef> refs{std::move(L.diffuseTexture), std::move(L.specularTexture)};
    resolveTextures(refs);
    L.diffuseTexture = std::move(refs[0]);
    L.specularTexture = std::move(refs[1]);
  }
  return out;
}

BackgroundDesc SceneExtractor::background() const {
  BackgroundDesc out = currentBackground();
  impl_->handedBackgroundRevision_ = out.revision;
  return out;
}

BackgroundDesc SceneExtractor::currentBackground() const {
  const std::uint64_t revision = impl_->refreshBackground();
  BackgroundDesc out = impl_->publishedBackground_;
  out.revision = revision;
  out.backgroundChanged = revision != impl_->handedBackgroundRevision_;
  return out;
}

BackgroundDesc SceneExtractor::background(const X3DNode *layer) const {
  if (layer == context().activeLayer()) return background();
  return Impl::handOut(impl_->computeBackground(layer), impl_->handedBackgrounds_[layer]);
}

std::uint64_t SceneExtractor::Impl::refreshBackground() const {
  BackgroundDesc bg = computeBackground(ctx_.activeLayer());
  if (backgroundRevision_ == 0 || !bg.sameValue(publishedBackground_)) {
    publishedBackground_ = std::move(bg);
    ++backgroundRevision_;
  }
  return backgroundRevision_;
}

BackgroundDesc SceneExtractor::Impl::computeBackground(const X3DNode *layer) const {
  const X3DNode *b = ctx_.boundBackground(layer);
  return backgroundOf(b, b ? ctx_.worldTransformAny(b) : Mat4::identity());
}

BackgroundDesc SceneExtractor::Impl::backgroundOf(const X3DNode *b, Mat4 world) const {
  BackgroundDesc bg;
  if (b) {
    bg.node = b;
    if (orthonormalizeRotation(world)) {
      world.m[3] = world.m[7] = world.m[11] = 0.0f;
      world.m[12] = world.m[13] = world.m[14] = 0.0f;
      world.m[15] = 1.0f;
      bg.orientation = world;
    }
    bg.skyColor = geombounds::getField<std::vector<SFColor>>(*b, "skyColor", {});
    bg.skyAngle = geombounds::getField<std::vector<float>>(*b, "skyAngle", {});
    bg.groundColor =
        geombounds::getField<std::vector<SFColor>>(*b, "groundColor", {});
    bg.groundAngle =
        geombounds::getField<std::vector<float>>(*b, "groundAngle", {});
    bg.transparency = geombounds::getField<float>(*b, "transparency", 0.0f);
    // Panorama faces (§24.4.1 *Url lists, §24.4.5 *Texture nodes).
    const bool textured = dynamic_cast<const x3d::nodes::TextureBackground *>(b) != nullptr;
    TextureRef *faces[] = {&bg.front, &bg.back, &bg.left, &bg.right, &bg.top, &bg.bottom};
    const char *names[] = {"front", "back", "left", "right", "top", "bottom"};
    const std::string backgroundBase = textured ? baseUrl_ : baseUrlOf(b);
    for (int i = 0; i < 6; ++i) {
      if (textured) {
        *faces[i] = matsys::refOf(geombounds::getNode(*b, (std::string(names[i]) + "Texture").c_str()),
                          TextureRef::Slot::BaseColor);
      } else {
        faces[i]->source = TextureRef::Source::Url;
        faces[i]->url = geombounds::getField<MFString>(*b, (std::string(names[i]) + "Url").c_str(), {});
      }
      setTextureBase(*faces[i]);
      if (!textured) faces[i]->baseUrl = backgroundBase;
    }
    std::vector<TextureRef> refs;
    refs.reserve(6);
    for (TextureRef *face : faces) refs.push_back(std::move(*face));
    // Faces already carry their base: a Background's own provenance, or a
    // TextureBackground child's. Skip resolveTextures(), which would
    // overwrite the Background base with its face nodes' (none).
    configureTextureRefresh();
    applyTextureRefresh(refs);
    resolveTextureRefs(refs, textureResolver_, &textureMemo_, textureResolverWithBase_,
                       &staleTextures_, ctx_.findSystem<UrlRefreshSystem>());
    recordTextureLoads(refs);
    for (int i = 0; i < 6; ++i) *faces[i] = std::move(refs[i]);
  }
  return bg;
}

std::vector<RenderedTextureDesc> SceneExtractor::Impl::renderedTextures() const {
  std::vector<RenderedTextureDesc> out;
  const auto *schedule = ctx_.findSystem<RenderedTextureSystem>();
  for (auto it = renderedTextureNodes_.rbegin(); it != renderedTextureNodes_.rend(); ++it) {
    const X3DNode *t = *it;
    RenderedTextureDesc d;
    d.node = t;
    d.width = std::max(1, geombounds::getField<int>(*t, "width", 128));
    d.height = std::max(1, geombounds::getField<int>(*t, "height", 128));
    d.colorDepth = std::clamp(geombounds::getField<int>(*t, "colorDepth", 4), 1, 4);
    // §18.4.7 dimensions (width, height, components) replaces the three fields
    // above once it differs from its default [128 128 4].
    const auto dims = geombounds::getField<std::vector<int>>(*t, "dimensions", {128, 128, 4});
    if (dims != std::vector<int>{128, 128, 4}) {
      if (dims.size() > 0) d.width = std::max(1, dims[0]);
      if (dims.size() > 1) d.height = std::max(1, dims[1]);
      if (dims.size() > 2) d.colorDepth = std::clamp(dims[2], 1, 4);
    }
    d.depthMap = geombounds::getField<bool>(*t, "depthMap", false);
    d.camera = renderedCamera(t);
    if (auto bg = findInRenderedScene(t, [](const X3DNode &n) {
          return x3d::nodes::X3DInterfaceRegistry::nodeImplements(
              &n, x3d::nodes::InterfaceId::X3DBackgroundNode);
        }))
      d.background = backgroundOf(bg->back(), frameAlong(*bg));
    d.background = handOut(std::move(d.background), handedBackgrounds_[t]);
    if (auto f = findInRenderedScene(t, [](const X3DNode &n) { return n.nodeTypeName() == "Fog"; }))
      d.fog = fogOf(f->back(), frameAlong(*f));
    d.fog = handOut(d.fog, handedFogs_[t]);
    if (auto nav = findInRenderedScene(
            t, [](const X3DNode &n) { return n.nodeTypeName() == "NavigationInfo"; }))
      d.headlight = geombounds::getField<bool>(*nav->back(), "headlight", true);
    RenderedTextureSystem::Capture capture;
    if (schedule) capture = schedule->capture(t);
    else capture.render = geombounds::getField<bool>(*t, "enabled", true);
    d.render = capture.render;
    if (capture.write) {
      d.output.write = true;
      d.output.frame = capture.frame;
      d.output.baseUrl = baseUrlOf(t);
      const bool numbered = !geombounds::getField<bool>(*t, "replaceImage", true);
      for (const std::string &url : geombounds::getField<MFString>(*t, "url", {}))
        d.output.urls.push_back(numbered ? numberedUrl(url, capture.frame) : url);
    }
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<GeneratedCubeMapDesc> SceneExtractor::Impl::generatedCubeMaps() {
  std::vector<GeneratedCubeMapDesc> out;
  const auto entry = [&](const TextureRef::GeneratedCube &g) -> GeneratedCubeMapDesc * {
    for (GeneratedCubeMapDesc &d : out)
      if (d.node == g.node) return &d;
    GeneratedCubeMapDesc d;
    d.node = g.node;
    d.update = g.update;
    d.size = g.size;
    d.render = g.update != "NONE";
    out.push_back(std::move(d));
    return nullptr;
  };
  // EnvironmentLights draw their cubes from their own origin.
  {
    LightSystem ls = lightSystem();
    WalkBudget budget(meshOptions_.maxWalkVisits);
    for (const EnvironmentLightDesc &L : ls.collectEnvironmentLights(
             scene_, ctx_.geoProjection(), budget, eyeWorld(), upWorld()))
      for (const TextureRef *r : {&L.diffuseTexture, &L.specularTexture})
        if (r->generatedCube.node && !entry(r->generatedCube)) out.back().worldOrigin = L.worldOrigin;
  }
  std::vector<RenderItemId> ids(liveIds_.begin(), liveIds_.end());
  std::sort(ids.begin(), ids.end());
  for (RenderItemId id : ids) {
    const RenderItem &it = items_.at(id);
    std::vector<const X3DNode *> sampled;
    const std::function<void(const std::vector<TextureRef> &)> scan =
        [&](const std::vector<TextureRef> &refs) {
          for (const TextureRef &r : refs) {
            if (r.generatedCube.node &&
                std::find(sampled.begin(), sampled.end(), r.generatedCube.node) == sampled.end()) {
              sampled.push_back(r.generatedCube.node);
              GeneratedCubeMapDesc *d = entry(r.generatedCube);
              if (!d) {
                d = &out.back();
                d->worldOrigin = it.worldTransform.transformPoint({0.0f, 0.0f, 0.0f});
              }
              d->users.push_back(id);
            }
            scan(r.multiStages);
          }
        };
    scan(it.material.textures);
    if (it.material.backMaterial) scan(it.material.backMaterial->textures);
    if (it.shaderProgram)
      for (const auto &field : it.shaderProgram->fields) scan(field.textures);
  }
  return out;
}

std::vector<FontLibraryDesc> SceneExtractor::fontLibraries() const {
  std::vector<FontLibraryDesc> out;
  for (const X3DNode *n : impl_->fontLibraryNodes_) {
    if (!geombounds::getField<bool>(*n, "load", true)) continue;
    FontLibraryDesc d;
    d.node = n;
    d.family = geombounds::getField<std::string>(*n, "family", {});
    d.urls = geombounds::getField<MFString>(*n, "url", {});
    d.baseUrl = impl_->baseUrlOf(n);
    if (const auto *refresh = context().findSystem<UrlRefreshSystem>())
      d.refreshGeneration = refresh->generation(n);
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<GeoMetadataDesc> SceneExtractor::geoMetadata() const {
  std::vector<GeoMetadataDesc> result;
  x3d::runtime::detail::forEachNode(scene(), [&](X3DNode *node) {
    const auto *metadata = dynamic_cast<const nodes::GeoMetadata *>(node);
    if (!metadata) return;
    GeoMetadataDesc entry;
    entry.node = metadata;
    entry.description = metadata->getDescription();
    entry.urls = metadata->getUrl();
    entry.load = metadata->getLoad();
    entry.baseUrl = impl_->baseUrlOf(metadata);
    for (const auto &target : metadata->getData())
      if (target) entry.data.push_back(target.get());

    entry.summary = geo::metadataSummary(*metadata);
    result.push_back(std::move(entry));
  });
  return result;
}

AssetResult SceneExtractor::resolveGeoMetadata(const nodes::GeoMetadata &metadata,
                                               std::size_t *chosen) const {
  const auto &urls = metadata.getUrl();
  if (chosen) *chosen = urls.size();
  if (urls.empty()) return AssetResult::makeFailed();
  if (!metadata.getLoad() || !impl_->resourceResolver_) return AssetResult::makePending();
  return resolveCandidates(*impl_->resourceResolver_, urls,
                           {{}, impl_->baseUrlOf(&metadata), AssetKind::Metadata, &metadata, "url"},
                           chosen);
}

std::string SceneExtractor::numberedUrl(const std::string &url, int frame) {
  const std::size_t slash = url.find_last_of('/');
  const std::size_t dot = url.find_last_of('.');
  const std::size_t cut =
      dot != std::string::npos && (slash == std::string::npos || dot > slash) ? dot : url.size();
  return url.substr(0, cut) + std::to_string(frame) + url.substr(cut);
}

CameraDesc SceneExtractor::Impl::renderedCamera(const X3DNode *texture) const {
  auto found = findInRenderedScene(texture, [](const X3DNode &n) {
    return x3d::nodes::X3DInterfaceRegistry::nodeImplements(
        &n, x3d::nodes::InterfaceId::X3DViewpointNode);
  });
  if (!found) return handOut(ctx_.cameraOf(ctx_.activeLayer()), handedCameras_[texture]);
  const X3DNode *vp = found->back();
  const auto nav = findInRenderedScene(
      texture, [](const X3DNode &n) { return n.nodeTypeName() == "NavigationInfo"; });
  CameraDesc cam;
  cam.viewMatrix = (frameAlong(*found) * ctx_.viewpointLocalPose(*vp)).inverse();
  X3DExecutionContext::applyViewpointProjection(cam, vp, nav ? nav->back() : nullptr);
  return handOut(cam, handedCameras_[texture]);
}

Mat4 SceneExtractor::Impl::frameAlong(const PathKey &path) const {
  Mat4 world = Mat4::identity();
  for (const X3DNode *n : path)
    if (TransformSystem::isTransform(n))
      world = world * TransformSystem::localMatrix(n, ctx_.geoProjection());
  return world;
}

LightSystem SceneExtractor::Impl::lightSystem() const {
  LightSystem ls;
  ls.forcedLodLevels = &ctx_.forcedLodLevels();
  ls.renderedView = [this](const X3DNode *texture) {
    return std::make_pair(eyeWorld(texture), upWorld(texture));
  };
  return ls;
}

FogDesc SceneExtractor::Impl::fogOf(const X3DNode *n, const Mat4 &world) const {
  FogDesc f;
  if (n) {
    f.color = geombounds::getField<SFColor>(*n, "color", SFColor{1.0f, 1.0f, 1.0f});
    // fogType is an SFEnum; read its token to stay decoupled from the
    // generated enum-class type (enumToken in FieldRead.hpp).
    const std::string tok = enumToken(*n, "fogType", "LINEAR");
    f.fogType = (tok == "EXPONENTIAL") ? FogDesc::Type::Exponential
                                       : FogDesc::Type::Linear;
    f.visibilityRange =
        geombounds::getField<float>(*n, "visibilityRange", 0.0f);
    LocalFogSystem::resolveDistanceFrame(world, f.visibilityRange, f.worldToFogDistance);
  }
  return f;
}

FogDesc SceneExtractor::Impl::currentFog(const X3DNode *layer) const {
  const X3DNode *n = ctx_.boundFog(layer);
  return fogOf(n, n ? ctx_.worldTransformAny(n) : Mat4::identity());
}

CameraDesc SceneExtractor::Impl::handOut(CameraDesc value, std::optional<CameraDesc> &last) {
  value.cameraChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

FogDesc SceneExtractor::Impl::handOut(FogDesc value, std::optional<FogDesc> &last) {
  value.fogChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

BackgroundDesc SceneExtractor::Impl::handOut(BackgroundDesc value, std::optional<BackgroundDesc> &last) {
  value.backgroundChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

Aabb SceneExtractor::sceneWorldBounds() const {
  Aabb out; // empty == union identity.
  for (RenderItemId id : liveIds_) {
    const RenderItem &it = impl_->items_[id];
    if (it.renderedTexture) continue; // drawn into a texture, not the world
    Aabb local;
    if (it.geometry_ext.is_packed()) {
      // A resolver may fill PackedMesh::bounds; otherwise read the slab.
      const PackedMesh &packed = *it.geometry_ext.packed;
      local = packed.bounds.empty ? PackedMeshView(packed).computeBounds() : packed.bounds;
    } else {
      for (const SFVec3f &p : it.mesh->positions) local.expand(p);
    }
    if (!local.empty) out.unionWith(local.transformed(it.worldTransform));
  }
  return out;
}

bool SceneExtractor::visitVisiblePlacements(const VisiblePlacementVisitor &visit) const {
  return Impl::visitVisiblePlacements(context(), visit, &scene(),
                                      WalkBudget(meshOptions().maxWalkVisits, &meshOptions().budget));
}

bool SceneExtractor::Impl::visitVisiblePlacements(const X3DExecutionContext &ctx,
                                            const VisiblePlacementVisitor &visit,
                                            const Scene *scene, WalkBudget budget) {
  PathKey path;
  auto peers = scene ? protoPeersInSceneOrder(*scene) : ProtoPeersByPrimary{};
  if (scene)
    if (const auto *inlines = ctx.findSystem<InlineRuntimeSystem>())
      inlines->visitActiveGeoLodTiles([&](const auto *, const Scene &tile) {
        peers.merge(protoPeersInSceneOrder(tile));
      });
  const auto withPeers = [&](auto &self, const X3DNode *node, auto &seen,
                             const auto &emit, std::size_t depth = 0) -> void {
    if (!node || !seen.insert(node).second || budget.tripped) return;
    if (depth >= kMaxNestingDepth) { budget.tripped = true; return; }
    emit(node);
    if (const auto found = peers.find(node); found != peers.end())
      for (const auto *peer : found->second) self(self, peer, seen, emit, depth + 1);
  };
  std::unordered_map<const X3DNode *, SFVec3f> eyes;
  const auto walk = [&](auto &self, const X3DNode *node, Mat4 here, const X3DNode *layer,
                        bool inSkin, bool inLayout) -> void {
    if (scene && node && path.size() >= kMaxNestingDepth) { budget.tripped = true; return; }
    if (!node || !budget.spend() || path.size() >= kMaxNestingDepth ||
        std::find(path.begin(), path.end(), node) != path.end() ||
        !geombounds::getField<bool>(*node, "visible", true) || zeroScale(node))
      return;

    path.push_back(node);
    auto [view, firstOnLayer] = eyes.try_emplace(layer);
    if (firstOnLayer) view->second = ctx.cameraWorldPosition(layer);
    const SFVec3f eye = view->second;
    inLayout = inLayout || layout::isLayoutFrame(node);
    if (inLayout) {
      here = ctx.layoutPathFrame(path, node);
    } else if (TransformSystem::isTransform(node)) {
      here = here * TransformSystem::localMatrix(node, ctx.geoProjection());
    } else if (const auto *billboard = dynamic_cast<const x3d::nodes::Billboard *>(node)) {
      here = here * billboardLocalMatrix(here, eye, ctx.cameraWorldUp(layer),
                                         billboard->getAxisOfRotation());
    }

    if (visit(path, here, layer, inSkin)) {
      std::unordered_set<const X3DNode *> siblings;
      visitPlacementChildren(*node, here, path, eye, ctx.forcedLodLevels(), false, ctx.inlineScenes(),
          [&](const X3DNode *child, PlacementBranch branch) {
            const auto *childLayer = path.size() == 1 && layering::isLayerSet(node)
                ? child : layer;
            const auto emit = [&](const X3DNode *sibling) {
              self(self, sibling, here, childLayer, inSkin || branch == PlacementBranch::Skin, inLayout);
            };
            if (scene) withPeers(withPeers, child, siblings, emit);
            else emit(child);
          });
    }
    path.pop_back();
  };

  const auto *layerSet = ctx.layerIndex().layerSet();
  const bool drawLayerZero = layering::rendered(layerSet, nullptr);
  const auto emitRoot = [&](const X3DNode *root) {
    if (root == layerSet || drawLayerZero) walk(walk, root, Mat4::identity(), nullptr, false, false);
  };
  if (scene) {
    std::unordered_set<const X3DNode *> roots;
    for (const auto &root : scene->rootNodes) withPeers(withPeers, root.get(), roots, emitRoot);
  } else {
    for (const X3DNode *root : ctx.sceneRoots()) emitRoot(root);
  }
  return !budget.tripped;
}

Aabb SceneExtractor::visibleGeometryBounds(const X3DExecutionContext &ctx) {
  Aabb result;
  std::map<std::pair<const X3DNode *, const X3DNode *>, Aabb> boundsByGeometry;
  const auto boundsOf = [&](const X3DNode *geom, const PathKey &path) -> const Aabb & {
    const auto *owner = Impl::displacingCoordOwner(geom, path);
    auto [entry, inserted] = boundsByGeometry.try_emplace({geom, owner});
    Aabb &bounds = entry->second;
    if (!inserted) return bounds;
    if (!owner) {
      bounds = dynamic_cast<const x3d::nodes::Text *>(geom)
          ? ctx.localBounds(geom) : localGeometryBounds(geom, ctx.geoProjection());
    }
    if (bounds.empty) {
      MeshBuildOptions options;
      options.hanimCoordOwner = owner;
      const auto mesh = buildLocalMesh(geom, ctx.geoProjection(), options);
      for (const auto &point : mesh.positions) bounds.expand(point);
    }
    return bounds;
  };

  Impl::visitVisiblePlacements(ctx, [&](const PathKey &path, const Mat4 &here, const X3DNode *, bool inSkin) {
    const auto *node = path.back();
    if (dynamic_cast<const x3d::nodes::ParticleSystem *>(node)) {
      result.unionWith(ctx.localBounds(node).transformed(here));
      return false;
    }
    const auto geometry = geombounds::sfGeometry(*node);
    const bool directSkinGeometry = inSkin && recognizedGeometryType(node->nodeTypeName()) &&
        std::none_of(path.begin(), path.end() - 1, [](const X3DNode *ancestor) {
          return dynamic_cast<const x3d::nodes::Shape *>(ancestor) != nullptr;
        });
    if (geometry) result.unionWith(boundsOf(geometry.get(), path).transformed(here));
    else if (isVolumeData(node) || dynamic_cast<const x3d::nodes::GaussianSplats *>(node) ||
             directSkinGeometry)
      result.unionWith(boundsOf(node, path).transformed(here));
    return true;
  });
  return result;
}

X3DExecutionContext::SoundPlacements SceneExtractor::visibleSoundPlacements(const X3DExecutionContext &ctx) {
  X3DExecutionContext::SoundPlacements result;
  Impl::visitVisiblePlacements(ctx, [&](const PathKey &path, const Mat4 &here, const X3DNode *layer, bool) {
    const auto *node = path.back();
    if (dynamic_cast<const x3d::nodes::Sound *>(node)) {
      result.try_emplace(node, X3DExecutionContext::SoundPlacement{here, layer});
      return false;
    }
    return !dynamic_cast<const x3d::nodes::ParticleSystem *>(node);
  });
  return result;
}

std::vector<X3DExecutionContext::SoundInstance>
SceneExtractor::visibleSoundInstances(const X3DExecutionContext &ctx) {
  std::vector<X3DExecutionContext::SoundInstance> result;
  Impl::visitVisiblePlacements(ctx, [&](const PathKey &path, const Mat4 &here, const X3DNode *layer, bool) {
    const auto *node = path.back();
    if (dynamic_cast<const x3d::nodes::Sound *>(node) ||
        dynamic_cast<const x3d::nodes::SpatialSound *>(node)) {
      result.push_back({path, {here, layer}});
      return false;
    }
    return !dynamic_cast<const x3d::nodes::ParticleSystem *>(node);
  });
  return result;
}

std::vector<BoundingBoxDisplayDesc> SceneExtractor::Impl::boundingBoxDisplays() const {
  struct Entry {
    BoundingBoxDisplayDesc desc;
    Aabb computed;
  };
  std::vector<Entry> entries;
  PathKey path;
  std::vector<Mat4> localFrames;
  std::vector<std::size_t> computedScopes;
  WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  std::map<std::pair<const X3DNode *, const X3DNode *>, Aabb> hiddenBounds;

  const auto meshBounds = [](const MeshData &mesh) {
    Aabb bounds;
    for (const SFVec3f &point : mesh.positions) bounds.expand(point);
    return bounds;
  };
  const auto boundsAt = [&](const X3DNode *node, bool inSkin) -> Aabb {
    if (dynamic_cast<const x3d::nodes::ParticleSystem *>(node))
      return ctx_.localBounds(node);

    const auto item = findPath(path, PathKeyHash{}(path));
    if (item != index_.end() && liveIds_.contains(item->second)) {
      const auto &record = items_[item->second];
      if (record.geometry_ext.is_packed()) {
        const PackedMesh &packed = *record.geometry_ext.packed;
        return packed.bounds.empty ? PackedMeshView(packed).computeBounds() : packed.bounds;
      }
      return meshBounds(*record.mesh);
    }

    const auto geometry = geombounds::sfGeometry(*node);
    const X3DNode *geom = geometry.get();
    const bool directSkinGeometry = inSkin && recognizedGeometryType(node->nodeTypeName()) &&
        std::none_of(path.begin(), path.end() - 1, [](const X3DNode *ancestor) {
          return dynamic_cast<const x3d::nodes::Shape *>(ancestor) != nullptr;
        });
    if (!geom && (isVolumeData(node) ||
                  dynamic_cast<const x3d::nodes::GaussianSplats *>(node) || directSkinGeometry))
      geom = node;
    if (!geom) return {};

    const X3DNode *owner = displacingCoordOwner(geom, path);
    auto [slot, first] = hiddenBounds.try_emplace({geom, owner});
    if (first) {
      slot->second = ctx_.localBounds(geom);
      if ((slot->second.empty || owner) && !dynamic_cast<const x3d::nodes::Text *>(geom)) {
        MeshBuildOptions options = meshOptions_;
        options.hanimCoordOwner = owner;
        if (const auto set = nurbsSetOf_.find(geom); set != nurbsSetOf_.end())
          options.nurbsSet = set->second;
        const auto mesh = buildLocalMesh(geom, ctx_.geoProjection(), options, nullptr);
        if (!mesh.positions.empty()) slot->second = meshBounds(mesh);
      }
    }
    return slot->second;
  };

  const auto walkBoxes = [&](auto &self, const X3DNode *node, const Mat4 &parent,
                             bool inSkin) -> void {
    if (!node || !budget.spend() || path.size() >= kMaxNestingDepth ||
        std::find(path.begin(), path.end(), node) != path.end())
      return;

    Mat4 local;
    const Mat4 here = placementFrame(node, parent, path, local);
    path.push_back(node);
    localFrames.push_back(local);
    const std::size_t scopeMark = computedScopes.size();
    if (geombounds::getField<bool>(*node, "bboxDisplay", false)) {
      auto &desc = entries.emplace_back().desc;
      desc.node = node;
      desc.path = path;
      desc.world = here;
      desc.layer = layerOrdinalOf(path);
      desc.renderedTexture = rendered::sceneOfPath(path);
      const auto size = geombounds::getField<SFVec3f>(*node, "bboxSize", {-1, -1, -1});
      desc.authored = size.x >= 0 && size.y >= 0 && size.z >= 0;
      if (desc.authored) {
        desc.size = size;
        desc.center = geombounds::getField<SFVec3f>(*node, "bboxCenter", {});
      } else {
        computedScopes.push_back(entries.size() - 1);
      }
    }

    if (!computedScopes.empty()) {
      const Aabb bounds = boundsAt(node, inSkin);
      if (!bounds.empty) {
        // Compose only the frames below each scope. This also works under a
        // singular ancestor, where there is no world-to-local inverse.
        Mat4 relative = Mat4::identity();
        std::size_t depth = path.size();
        for (auto scope = computedScopes.rbegin(); scope != computedScopes.rend(); ++scope) {
          auto &entry = entries[*scope];
          while (depth > entry.desc.path.size()) relative = localFrames[--depth] * relative;
          entry.computed.unionWith(bounds.transformed(relative));
        }
      }
    }
    if (!dynamic_cast<const x3d::nodes::ParticleSystem *>(node)) {
      visitPlacementChildren(*node, here, path, [&](const X3DNode *child, PlacementBranch branch) {
        if (child && child->nodeTypeName() != "ClipPlane")
          self(self, child, here, inSkin || branch == PlacementBranch::Skin);
      });
    }
    computedScopes.resize(scopeMark);
    localFrames.pop_back();
    path.pop_back();
  };

  const X3DNode *layerSet = rootLayerSet();
  const bool layerZeroRendered = !layerSet || layerSetOrderLists(*layerSet, 0);
  std::unordered_set<const X3DNode *> seen;
  for (const auto &root : scene_.rootNodes)
    if (root && (root.get() == layerSet || layerZeroRendered) && seen.insert(root.get()).second)
      walkBoxes(walkBoxes, root.get(), Mat4::identity(), false);
  for (const X3DNode *texture : renderedTextureNodes_) {
    path = {texture};
    localFrames = {Mat4::identity()};
    seen.clear();
    for (const auto &child : geombounds::getField<layering::NodeList>(*texture, "children", {}))
      if (child && seen.insert(child.get()).second)
        walkBoxes(walkBoxes, child.get(), Mat4::identity(), false);
  }

  std::vector<BoundingBoxDisplayDesc> out;
  out.reserve(entries.size());
  for (auto &entry : entries) {
    if (!entry.desc.authored) {
      if (entry.computed.empty) continue;
      entry.desc.center = entry.computed.center();
      entry.desc.size = entry.computed.size();
    }
    out.push_back(std::move(entry.desc));
  }
  return out;
}

std::vector<DisPduVisualDesc> SceneExtractor::disPduVisuals() const {
  std::vector<DisPduVisualDesc> out;
  for (const PathKey &path : impl_->disPduPaths_) {
    const X3DNode *n = path.back();
    const int which = geombounds::getField<int>(*n, "whichGeometry", 1);
    if (which < 0) continue; // -1: no geometry
    DisPduVisualDesc d;
    d.node = n;
    d.path = path;
    d.world = impl_->frameAlong(path);
    // §28.4.4-28.4.6: non-zero geoCoords place the radio on the globe in its
    // geoSystem, as for EspduTransform; the box is in that tangent frame.
    const SFVec3d coords = geo::fieldOf<SFVec3d>(*n, "geoCoords", {0, 0, 0});
    Mat4 tangent;
    if ((coords.x != 0 || coords.y != 0 || coords.z != 0) &&
        geo::tangentFrameOf(*n, coords, tangent, context().geoProjection()))
      d.world = d.world * tangent;
    d.whichGeometry = which;
    d.bboxCenter = geombounds::getField<SFVec3f>(*n, "bboxCenter", SFVec3f{0.0f, 0.0f, 0.0f});
    d.bboxSize = geombounds::getField<SFVec3f>(*n, "bboxSize", SFVec3f{-1.0f, -1.0f, -1.0f});
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<LayerDesc> SceneExtractor::layers() const {
  std::vector<LayerDesc> out;
  const X3DNode *set = impl_->rootLayerSet();
  const X3DNode *active = context().activeLayer();
  auto describe = [&](const X3DNode *layer, int ordinal) {
    LayerDesc d;
    d.node = layer;
    d.ordinal = ordinal;
    d.active = layer == active;
    d.pickable = layering::pickable(layer);
    if (layer)
      if (auto vp = geombounds::getNode(*layer, "viewport")) d.viewport = Impl::viewportFractionsOf(*vp);
    d.camera = camera(layer);
    d.background = background(layer);
    d.fog = fog(layer);
    d.navigationInfo = context().boundNavigationInfo(layer);
    d.headlight = !d.navigationInfo ||
                  geombounds::getField<bool>(*d.navigationInfo, "headlight", true);
    return d;
  };
  if (!set) {
    out.push_back(describe(nullptr, 0));
    return out;
  }
  for (int ordinal : geombounds::getField<std::vector<int>>(*set, "order", {0})) {
    const X3DNode *layer = layering::layerAt(set, ordinal);
    if (ordinal != 0 && !layer) continue; // out of range, negative or empty slot
    if (layer && !layering::read<bool>(*layer, "visible", true)) continue;
    out.push_back(describe(layer, ordinal));
  }
  return out;
}

void SceneExtractor::Impl::updateLiveGeometry(const RenderDelta &delta) {
  for (RenderItemId id : delta.removed) liveIds_.erase(id);
  liveIds_.insert(delta.added.begin(), delta.added.end());
  if (!delta.added.empty() || !delta.removed.empty()) lightFrameDirty_ = true;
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
  const auto px = viewportRegion(region, ctx_.surface().width, ctx_.surface().height);
  const auto rect = layout::outermostRectangle(layout::LayoutParams::of(*layout),
                                               static_cast<float>(px.width),
                                               static_cast<float>(px.height));
  const auto unit = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
  return region.nested({unit(rect.left), unit(rect.right), unit(rect.bottom), unit(rect.top)});
}

void SceneExtractor::Impl::refreshSelection(RenderDelta &delta) {
  // Keep the post-incremental records: concurrent scalar edits have already
  // refreshed their payloads. Rebuild active dependencies, including empty
  // selections, using the same scoped traversal as a full snapshot.
  const auto oldLive = liveIds_;
  struct ItemScopes {
    int localFog;
    std::vector<std::size_t> lights;
    ClipPlaneList clipPlanes;
    GeomId geometry;
    // The walk re-emits every live record's appearance-derived payload. A
    // texture can finish resolving, or a shader or skin binding be re-selected,
    // without any dirty dependency; compare to publish those as updates.
    MaterialDesc material;
    std::optional<ShaderProgramDesc> shaderProgram;
    std::optional<RenderItem::SkinDesc> skin;
  };
  std::unordered_map<RenderItemId, ItemScopes> before;
  for (auto id : oldLive) {
    auto &item = items_[id];
    // Moved, not copied: a surviving record is overwritten by the walk below,
    // and a record leaving the selection gets its payload moved back.
    before.emplace(id, ItemScopes{item.localFog, item.lights, item.clipPlanes, item.geometry,
                                  std::move(item.material), std::move(item.shaderProgram),
                                  std::move(item.skin)});
  }
  auto walked = snapshot(true);
  std::unordered_set<RenderItemId> next(walked.added.begin(), walked.added.end());
  delta.added.clear(); delta.removed.clear();
  for (RenderItemId id : oldLive)
    if (!next.count(id)) {
      delta.removed.push_back(id);
      auto &old = before.at(id); auto &rec = items_[id];
      rec.material = std::move(old.material);
      rec.shaderProgram = std::move(old.shaderProgram);
      rec.skin = std::move(old.skin);
    }
  // Scalar refresh may already have published updates. Preserve that prefix
  // and append each newly discovered update once, in the existing walk order.
  std::unordered_set<RenderItemId> materialPublished(
      delta.updatedMaterial.begin(), delta.updatedMaterial.end());
  std::unordered_set<RenderItemId> skinPublished(
      delta.updatedSkinPose.begin(), delta.updatedSkinPose.end());
  std::unordered_set<RenderItemId> geometryPublished(
      delta.updatedGeometry.begin(), delta.updatedGeometry.end());
  auto publish = [](std::vector<RenderItemId> &ids,
                    std::unordered_set<RenderItemId> &published,
                    RenderItemId id) {
    if (published.insert(id).second) ids.push_back(id);
  };
  for (RenderItemId id : next) {
    if (!oldLive.count(id)) { delta.added.push_back(id); continue; }
    const auto &old = before.at(id); const auto &now = items_[id];
    if (!(old.material == now.material) || old.shaderProgram != now.shaderProgram)
      publish(delta.updatedMaterial, materialPublished, id);
    if (old.skin != now.skin) publish(delta.updatedSkinPose, skinPublished, id);
    // These descriptors have no narrow update channel. Only records whose
    // descriptors changed need remove-before-add publication.
    bool stateChanged = old.localFog != now.localFog || old.lights != now.lights ||
                        old.clipPlanes.size != now.clipPlanes.size;
    for (std::size_t i = 0; !stateChanged && i < old.clipPlanes.size; ++i) {
      const auto &a = old.clipPlanes.items[i]; const auto &b = now.clipPlanes.items[i];
      stateChanged = a.node != b.node || a.planeWorld != b.planeWorld;
    }
    if (stateChanged) { delta.removed.push_back(id); delta.added.push_back(id); }
    // External packed payloads are re-resolved by the walk, with no immutable
    // mesh cache to prove content equality.
    if (now.geometry_ext.is_packed() || old.geometry != now.geometry)
      publish(delta.updatedGeometry, geometryPublished, id);
  }
  // No cached payload may outlive its source dependencies. A field in an
  // inactive level does not reach the active reverse index, so a deselected
  // geometry's raw mesh stays cached only as DORMANT, with its own source
  // index (dormantOwners_): a DirtyField on any source evicts it in delta()
  // before it can be reselected. A viewer on an LOD range boundary then gets
  // the same mesh and GeomId back on every crossing instead of a rebuild.
  dormantGeometry_.clear();
  dormantOwners_.clear();
  std::unordered_set<const X3DNode *> inactive;
  for (const auto &cached : rawMeshCache_) // not bound: clang 14 lambda capture
    if (const X3DNode *geom = cached.first; !geomOwners_.count(geom)) {
      dormantGeometry_.insert(geom);
      forEachGeometrySource(geom, PathKey{}, [&](const X3DNode *source) {
        dormantOwners_[source].insert(geom);
      });
    }
  // A geometry can remain active under one Segment or Site while another
  // variant loses its displacer dependencies. Evict the owner's variants together.
  std::set<std::pair<const X3DNode *, const X3DNode *>> activeOwners;
  for (auto id : next) {
    const auto &item = items_[id];
    if (const auto *segment = displacingCoordOwner(item.geometry.node, item.path))
      activeOwners.emplace(item.geometry.node, segment);
  }
  for (const auto &[geom, placements] : unplacedGeometry_)
    for (const auto &placement : placements)
      if (const auto *segment = displacingCoordOwner(geom, placement.path))
        activeOwners.emplace(geom, segment);
  // Displaced (HAnimSegment/HAnimSite) variants depend on path-scoped displacers that
  // the dormant index does not cover: evict them, and their owner, as before.
  for (const auto &[key, entry] : displacedMeshCache_)
    if (!activeOwners.count(key)) inactive.insert(key.first);
  for (const auto *geom : inactive) {
    evictMeshCache(geom);
    advanceGeometryVersion(geom);
    dormantGeometry_.erase(geom);
  }
  for (auto *ids : {&delta.added, &delta.removed}) std::sort(ids->begin(), ids->end());
}

bool SceneExtractor::Impl::refreshStructureScoped(RenderDelta &delta) {
  const auto &edit = ctx_.placementEdit_;
  if (edit.before != topologyRevision_ || edit.after != ctx_.sceneTopologyRevision() ||
      ctx_.scene_ != &scene_ || !ctx_.sceneNodes().contains(edit.parent) ||
      !meshOptions_.scopedSelectionRefresh || !census_.canEditStructure() ||
      !scene_.protoPeerNodes.empty() || !scene_.expandedInlines.empty() ||
      !scene_.expandedSources.empty() || (scene_.authorFields && scene_.authorFields->entryCount()) ||
      budgetExceeded() || !sizeDropped_.empty() || !geometryDiagnostics_.empty() ||
      visibility_.anyLimit() || currentVisibilityInputs().anyLimit())
    return false;

  // Only ordinary, uniquely placed grouping edges can resume without
  // replaying the enclosing selection, private scene or descriptor scope.
  auto path = ctx_.placementEditPath();
  if (path.empty() || !entryMatrix_.contains(edit.parent)) return false;
  bool rooted = false;
  for (const auto &root : scene_.rootNodes) {
    if (root.get() == path.front()) rooted = true;
    else if (std::find(path.begin() + 1, path.end(), root.get()) != path.end()) return false;
  }
  if (!rooted) return false;
  std::span<const SFNode> children;
  for (std::size_t i = 0; i < path.size(); ++i) {
    const auto *node = path[i];
    if (node == edit.parent && !edit.firstChild) {
      if (typeid(*node) != typeid(nodes::Inline) ||
          !geombounds::getField<bool>(*node, "visible", true)) return false;
      auto it = scene_.expandedInlineScenes.find(node);
      if (it != scene_.expandedInlineScenes.end()) children = it->second->rootNodes;
      break;
    }
    if (typeid(*node) != typeid(nodes::Group) && typeid(*node) != typeid(nodes::Transform))
      return false;
    const auto &group = x3d::core::nodeCast<const nodes::X3DGroupingNode>(*node);
    if (!group.getVisible() || zeroScale(node)) return false;
    const auto &members = group.getChildren();
    if (node == edit.parent) {
      if (*edit.firstChild > members.size()) return false;
      children = std::span(members).subspan(*edit.firstChild);
    } else if (std::none_of(members.begin(), members.end(),
                            [&](const auto &child) { return child.get() == path[i + 1]; })) {
      return false;
    }
  }

  // Census the entire arriving graph, including inactive choices. When no
  // scope-bearing node enters or leaves, every existing census flag holds.
  Census incoming;
  WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
  std::unordered_set<const X3DNode *> seen;
  const auto check = [&](auto &self, const SFNode &node, std::size_t depth) -> bool {
    if (!node) return true;
    if (!budget.spend() || depth >= kMaxNestingDepth || !ctx_.sceneNodes().contains(node.get()))
      return false;
    if (!seen.insert(node.get()).second) return true;
    // Reattaching an existing placement can change which USE is first
    // in scene order. Appending a new ID would preserve the old order.
    if (edit.firstChild && entryMatrix_.contains(node.get())) return false;
    incoming.include(node.get());
    if (!incoming.canEditStructure() || hasNodeKind(node.get(), kKindInline)) return false;
    // Rebuilding geometry in the scalar pass can independently add or
    // remove the same placement. Let the full walk settle overlapping edits.
    if (ctx_.dirtyTracker().flags(node.get()) & DirtyField) return false;
    bool ok = true;
    forEachChildNode(*node, [&](const FieldInfo &, const SFNode &child) {
      if (ok) ok = self(self, child, depth + 1);
    });
    return ok;
  };
  for (const auto &child : children)
    if (!check(check, child, path.size())) return false;

  census_.revision = edit.after;
  worldSources_.clear();
  worldSourcesRevision_.reset();
  deltaLocalXf_.clear();
  return refreshSelectionScoped(delta, {std::move(path)}, children);
}

// The context verified that none of the departing nodes remain reachable.
// Drop their keys before an arriving node can reuse an address, including
// geometry from inactive choices which has no live placement to retire.
void SceneExtractor::Impl::forgetInlineNodes() {
  scopedPaths_.erase(ctx_.placementEdit_.parent);
  for (const auto *node : ctx_.placementEdit_.retired) {
    scopedPaths_.erase(node);
    entryMatrix_.erase(node);
    zeroScaled_.erase(node);
    itemStateDeps_.erase(node);
    transformDeps_.erase(node);
    geomDeps_.erase(node);
    materialDeps_.erase(node);
    geomOwners_.erase(node);
    dormantGeometry_.erase(node);
    dormantOwners_.erase(node);
    shaderMemo_.erase(node);
    textureRefreshSeen_.erase(node);
    reportedLoads_.erase(node);
    evictMeshCache(node);
    if (auto it = geomVersions_.find(node); it != geomVersions_.end()) {
      if (it->second == std::numeric_limits<std::uint32_t>::max())
        throw std::overflow_error("geometry content identity exhausted; take a full snapshot");
      geomVersionFloor_ = std::max(geomVersionFloor_, it->second + 1);
      geomVersions_.erase(it);
    }
  }
}

bool SceneExtractor::Impl::refreshSelectionScoped(RenderDelta &delta, std::vector<PathKey> changed,
                                            std::optional<std::span<const SFNode>> children) {
  deltaSources_.clear();
  // A subtree walk leaves records outside the switched placements alone.
  // Their scopes and the published light and fog lists must still be current.
  refreshCensus(false);
  if (!meshOptions_.scopedSelectionRefresh || census_.scopedSelectionBlocked ||
      census_.renderedTextures ||
      budgetExceeded() || !sizeDropped_.empty())
    return false;

  // A switched placement below another switched one is re-walked with it.
  std::sort(changed.begin(), changed.end(),
            [](const PathKey &a, const PathKey &b) { return a.size() < b.size(); });
  const auto under = [](const PathKey &path, const PathKey &prefix) {
    return path.size() > prefix.size() &&
           std::equal(prefix.begin(), prefix.end(), path.begin());
  };
  std::vector<PathKey> roots;
  for (auto &path : changed)
    if (std::none_of(roots.begin(), roots.end(),
                     [&](const PathKey &root) { return under(path, root); }))
      roots.push_back(std::move(path));

  struct Choice {
    Mat4 world;
    std::shared_ptr<X3DNode> child;
  };
  std::vector<Choice> choices;
  choices.reserve(roots.size());
  LocalXfCache localXf;
  const auto &stateSubtrees = census_.lightOrFogSubtrees;
  for (const PathKey &root : roots) {
    const Mat4 here = worldAlongPath(root, localXf);
    if (children) {
      choices.push_back({here, {}});
      continue;
    }
    auto child = traversedChild(*root.back(), here, eyeWorld(root),
                                &ctx_.forcedLodLevels(), root);
    if (stateSubtrees.contains(selectionPlacements_.at(root)) ||
        stateSubtrees.contains(child.get()))
      return false;
    choices.push_back({here, std::move(child)});
  }

  std::optional<LightDependencies> currentLightDeps;
  std::optional<std::unordered_set<const X3DNode *>> currentFogDeps;
  if (!stateSubtrees.empty()) {
    // A collector can see choices the geometry walk skips. Concurrent edits
    // or a viewer-facing light can also change state outside the switched paths.
    const auto &dirty = ctx_.dirtyTracker();
    const bool stateMayHaveChanged = census_.selectionCanChangeLightOrFog ||
        meshOptions_.maxWalkVisits != kMaxGraphWalkVisits ||
        (lightDeps_.viewDependent &&
         (lightDeps_.eye != eyeWorld() || lightDeps_.up != upWorld())) ||
        std::any_of(dirty.changedNodes().begin(), dirty.changedNodes().end(),
                    [&](const X3DNode *node) {
          return (dirty.flags(node) & ~unsigned(DirtyBounds)) &&
              (stateSubtrees.contains(node) || hasNodeKind(node, kKindGeoOrigin));
        });
    if (stateMayHaveChanged && census_.lights) {
      WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
      currentLightDeps.emplace();
      if (lightSystem().collect(scene_, ctx_.geoProjection(), budget, eyeWorld(),
                                &*currentLightDeps, upWorld()) != lights_ || budget.tripped)
        return false;
    }
    if (stateMayHaveChanged && census_.localFogs) {
      WalkBudget budget(meshOptions_.maxWalkVisits, &meshOptions_.budget);
      LocalFogSystem fog;
      fog.forcedLodLevels = &ctx_.forcedLodLevels();
      currentFogDeps.emplace();
      if (fog.collect(scene_, ctx_.geoProjection(), budget, eyeWorld(), &*currentFogDeps) !=
              localFogs_ || budget.tripped)
        return false;
    }
  }

  const auto belowAny = [&](const PathKey &path) {
    return std::any_of(roots.begin(), roots.end(),
                       [&](const PathKey &root) { return under(path, root); });
  };

  // 1. Retire outgoing placements. An append has no outgoing paths.
  //    An unload also discards paths made dormant by earlier selections.
  std::unordered_set<RenderItemId> retired;
  const bool retirePaths = !children || !ctx_.placementEdit_.retired.empty();
  if (retirePaths) {
    for (const auto &root : roots)
      for (RenderItemId id : depsOf(scopedPaths_, root.back()))
        if ((children || liveIds_.contains(id)) && under(items_[id].path, root))
          retired.insert(id);
  }
  for (RenderItemId id : delta.added)
    if (belowAny(items_[id].path)) retired.insert(id);
  for (RenderItemId id : delta.removed)
    if (belowAny(items_[id].path)) retired.insert(id);
  const std::unordered_set<RenderItemId> alreadyRemoved(delta.removed.begin(),
                                                        delta.removed.end());
  std::erase_if(delta.added, [&](RenderItemId id) { return retired.count(id) != 0; });
  std::unordered_set<const X3DNode *> retiredGeometry;
  depRetire_.emplace();
  for (RenderItemId id : retired) {
    if (liveIds_.count(id) && !alreadyRemoved.count(id)) delta.removed.push_back(id);
    pendingMaterials_.erase(id);
    if (children) {
      // Only the surviving prefix can be read. Internal dependencies are
      // erased by node identity below, without following a released path.
      for (const auto *node : roots.front())
        if (plainTransform(node)) recordDep(transformDeps_, node, id);
      viewDependentItems_.erase(id);
      const auto &path = items_[id].path;
      index_.erase(findPath(path, PathKeyHash{}(path)));
      items_[id] = {};
      freeIds_.push_back(id);
      continue;
    }
    if (items_[id].geometry.node) retiredGeometry.insert(items_[id].geometry.node);
    retireReverseIndices(id);
  }
  applyDepRetire();

  if (retirePaths) {
    for (auto it = selectionPlacements_.begin(); it != selectionPlacements_.end();)
      it = belowAny(it->first) ? selectionPlacements_.erase(it) : std::next(it);
    for (auto it = unplacedPaths_.begin(); it != unplacedPaths_.end();)
      it = belowAny(*it) ? unplacedPaths_.erase(it) : std::next(it);
    for (auto it = unplacedGeometry_.begin(); it != unplacedGeometry_.end();) {
      std::erase_if(it->second, [&](const auto &placement) { return belowAny(placement.path); });
      if (it->second.empty()) {
        if (!children) retiredGeometry.insert(it->first);
        it = unplacedGeometry_.erase(it);
      } else {
        ++it;
      }
    }
    if (children) forgetInlineNodes();
  }

  // 2. A geometry no remaining placement uses loses its source owners. Its
  //    raw mesh stays cached as DORMANT, exactly as refreshSelection leaves
  //    it, so crossing back over an LOD range reuses mesh and GeomId.
  for (const X3DNode *geom : retiredGeometry) {
    if (geomDeps_.count(geom) || unplacedGeometry_.count(geom)) continue;
    const bool cached = rawMeshCache_.count(geom) != 0;
    forEachGeometrySource(geom, PathKey{}, [&](const X3DNode *source) {
      if (auto owners = geomOwners_.find(source); owners != geomOwners_.end()) {
        owners->second.erase(geom);
        if (owners->second.empty()) geomOwners_.erase(owners);
      }
      if (cached) dormantOwners_[source].insert(geom);
    });
    if (cached) dormantGeometry_.insert(geom);
  }

  // 3. Resume at the current placement frame, using the snapshot's mesh
  //    publication rules for new structural paths.
  const auto limit = children ? remainingVisits_ : meshOptions_.maxWalkVisits;
  walkBudget_ = WalkBudget(limit, &meshOptions_.budget);
  RenderDelta walked;
  ExternalGeometryAnswers externalAnswers;
  SnapshotMemo memo;
  SelectionTags tags;
  struct ResetTags {
    const SelectionTags *&active;
    ~ResetTags() { active = nullptr; }
  } resetTags{selectionTags_};
  for (std::size_t i = 0; i < roots.size(); ++i) {
    const auto &root = roots[i];
    const auto &[here, child] = choices[i];
    if (children) {
      activeClips_.clear();
      PathKey path = root;
      std::unordered_set<const X3DNode *> visited;
      for (const auto &node : *children)
        if (node && visited.insert(node.get()).second)
          walk(node.get(), here, path, walked, externalAnswers, &memo);
      if (budgetExceeded() || !sizeDropped_.empty()) return false;
      continue;
    }
    selectionPlacements_[root] = child.get();
    if (!child) continue;
    // Every applicable scope is already on this path. Extending a selection
    // path also preserves its layer, which is decided at the root LayerSet.
    if (!stateSubtrees.empty()) {
      lightsAlong(root, tags.lights);
      tags.localFog = localFogAlong(root, false);
      selectionTags_ = &tags;
    }
    activeClips_.clear();
    activeSkinHumanoid_ = nullptr;
    PathKey path = root;
    walk(child.get(), here, path, walked, externalAnswers);
  }
  const auto visits = limit - walkBudget_.remaining;
  remainingVisits_ -= std::min(remainingVisits_, visits);
  std::unordered_set<RenderItemId> added(delta.added.begin(), delta.added.end());
  for (RenderItemId id : walked.added)
    if (added.insert(id).second) delta.added.push_back(id);
  for (auto it = dormantGeometry_.begin(); it != dormantGeometry_.end();)
    it = geomOwners_.count(*it) ? dormantGeometry_.erase(it) : std::next(it);
  if (currentLightDeps) {
    lightDeps_ = std::move(*currentLightDeps);
    dropCoveredLightSelections();
  }
  if (currentFogDeps) {
    scopedStateDeps_ = *currentFogDeps;
    for (const X3DNode *node : *currentFogDeps)
      if (auto origin = geombounds::getNode(*node, "geoOrigin"))
        scopedStateDeps_.insert(origin.get());
  }
  for (auto *ids : {&delta.added, &delta.removed}) std::sort(ids->begin(), ids->end());
  return true;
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

void SceneExtractor::Impl::Census::include(const X3DNode *n) {
  const auto kind = nodeKind(n);
  if (kind & kKindGeometry) ++geometries;
  lights = lights || (kind & kKindLight);
  localFogs = localFogs || (kind & kKindLocalFog);
  renderedTextures = renderedTextures || (kind & kKindRenderedTexture);
  fontLibraries = fontLibraries || (kind & kKindFontLibrary);
  if (kind & kKindNurbsSet) nurbsSets.push_back(n);
  const auto type = n->nodeTypeName();
  if (!scopedSelectionBlocked) {
    scopedSelectionBlocked =
        type == "ClipPlane" || type == "ScreenGroup" || type == "ScreenFontStyle" ||
        type == "Layout" || type == "LayoutGroup" || type == "LayoutLayer" ||
        type.rfind("HAnim", 0) == 0 || type == "ReceiverPdu" || type == "SignalPdu" ||
        type == "TransmitterPdu";
  }
  structuralScope = structuralScope ||
      (kind & (kKindLayerSet | kKindGeoLOD | kKindText | kKindGeneratedCubeMap)) ||
      type == "Fog";
}

bool SceneExtractor::Impl::Census::canEditStructure() const {
  return !structuralScope && !scopedSelectionBlocked && !lights && !localFogs &&
         !renderedTextures && !fontLibraries && nurbsSets.empty();
}

void SceneExtractor::Impl::refreshCensus(bool force) {
  const auto revision = ctx_.sceneTopologyRevision();
  if (!force && census_.valid && census_.revision == revision) return;
  census_ = {};
  std::vector<const X3DNode *> lightOrFog;
  x3d::runtime::detail::forEachNode(scene_, [&](X3DNode *n) {
    census_.include(n);
    if (hasNodeKind(n, kKindLight | kKindLocalFog)) lightOrFog.push_back(n);
  });
  if (!lightOrFog.empty() && meshOptions_.scopedSelectionRefresh &&
      !census_.scopedSelectionBlocked && !census_.renderedTextures) {
    // Follow reverse containment from lights and fogs through every parent.
    // A visited set handles shared choices and cycles without expanding paths.
    std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> parents;
    x3d::runtime::detail::forEachNode(scene_, [&](X3DNode *n) {
      forEachChildNode(*n, [&](const FieldInfo &, const SFNode &child) {
        parents[child.get()].push_back(n);
      });
    });
    for (std::size_t i = 0; i < lightOrFog.size(); ++i) {
      const X3DNode *node = lightOrFog[i];
      if (!census_.lightOrFogSubtrees.insert(node).second) continue;
      census_.selectionCanChangeLightOrFog = census_.selectionCanChangeLightOrFog ||
          hasNodeKind(node, kKindLOD | kKindSwitch);
      if (const auto it = parents.find(node); it != parents.end())
        lightOrFog.insert(lightOrFog.end(), it->second.begin(), it->second.end());
    }
  }
  census_.valid = true;
  census_.revision = revision;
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

RenderDelta SceneExtractor::Impl::replacementSnapshot() {
  const auto oldIds = liveIds_;
  const auto oldLights = publishedLights_;
  const auto oldCamera = deltaCamera_;
  const auto oldFog = deltaFog_;
  const auto oldLocalFogs = localFogs_;
  const auto oldBackgroundRevision = deltaBackgroundRevision_;
  RenderDelta changed = fullSnapshot();
  // Inside delta() every flag compares against the previous delta's values.
  // fogChanged also covers the LocalFog list (snapshotLocalFogs()), which only
  // a replacement can change.
  changed.lightsChanged = oldLights != publishedLights_;
  changed.cameraChanged = !oldCamera || !deltaCamera_->sameValue(*oldCamera);
  changed.fogChanged = !oldFog || !deltaFog_->sameValue(*oldFog) ||
      oldLocalFogs != localFogs_;
  changed.backgroundChanged = oldBackgroundRevision != deltaBackgroundRevision_;
  changed.removed.assign(oldIds.begin(), oldIds.end());
  std::sort(changed.removed.begin(), changed.removed.end());
  return changed;
}

void SceneExtractor::Impl::appendAtlasInvalidations(
    std::unordered_map<const X3DNode *, GeometryChange> &changes) {
  if (invalidatedGlyphAtlases_.empty()) return;
  for (const auto &[geom, atlases] : glyphAtlasDeps_) {
    if (std::none_of(atlases.begin(), atlases.end(), [&](GlyphAtlasId id) {
          return invalidatedGlyphAtlases_.count(id) != 0;
        }))
      continue;
    auto &change = changes[geom];
    if (dormantGeometry_.erase(geom)) continue; // Only evict deselected meshes.
    change.sources.insert(geom);
    const auto &ids = depsOf(geomDeps_, geom);
    change.items.insert(ids.begin(), ids.end());
  }
  invalidatedGlyphAtlases_.clear();
}

void SceneExtractor::Impl::appendTextInvalidation(std::unordered_map<const X3DNode *, GeometryChange> &changes) {
  if (!textInvalidated_) return;
  textInvalidated_ = false;
  std::unordered_set<const X3DNode *> texts;
  for (RenderItemId id : liveIds_)
    if (dynamic_cast<const x3d::nodes::Text *>(items_[id].geometry.node))
      texts.insert(items_[id].geometry.node);
  for (const auto &unplaced : unplacedGeometry_)
    if (dynamic_cast<const x3d::nodes::Text *>(unplaced.first)) texts.insert(unplaced.first);
  // A deselected Text keeps no stale layout for its reselection.
  for (auto it = dormantGeometry_.begin(); it != dormantGeometry_.end();)
    if (dynamic_cast<const x3d::nodes::Text *>(*it) && !texts.count(*it)) {
      evictMeshCache(*it);
      advanceGeometryVersion(*it);
      it = dormantGeometry_.erase(it);
    } else {
      ++it;
    }
  for (const X3DNode *geom : texts) {
    auto &change = changes[geom];
    change.sources.insert(geom);
    const auto &ids = depsOf(geomDeps_, geom);
    change.items.insert(ids.begin(), ids.end());
  }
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

std::shared_ptr<const hanim::SkinBinding> SceneExtractor::Impl::skinBinding(const X3DNode *humanoid) {
  auto &binding = skinBindings_[humanoid];
  if (!binding) binding = std::make_shared<const hanim::SkinBinding>(
      hanim::compileBinding(*humanoid, ctx_.geoProjection()));
  return binding;
}

// Every animated joint reports DirtyLocalTransform. Only these two transform
// fields affect its bind frame, and generated joints expose them directly.
static std::pair<SFVec3f, SFRotation> skinBindFrame(const X3DNode &node) {
  if (typeid(node) == typeid(nodes::HAnimJoint)) {
    const auto &joint = x3d::core::nodeCast<const nodes::HAnimJoint>(node);
    return {joint.getCenter(), joint.getScaleOrientation()};
  }
  return {geombounds::getField<SFVec3f>(node, "center", {}),
          geombounds::getField<SFRotation>(node, "scaleOrientation", {0,0,1,0})};
}

void SceneExtractor::Impl::registerSkinDeps(const X3DNode *humanoid) {
  auto add = [&](auto &deps, const X3DNode *node) {
    if (!node) return;
    auto &owners = deps[node];
    if (std::find(owners.begin(), owners.end(), humanoid) == owners.end())
      owners.push_back(humanoid);
  };
  // ISO/IEC 19775-1 §26.3.1: displacer payload edits change the binding;
  // weight is evaluated as live pose state.
  auto addSkinDisplacer = [&](const X3DNode *d) {
    add(skinPoseDeps_, d);
    add(skinBindingDeps_, d);
    skinDisplacerInputs_[d] = {geombounds::getField<MFInt32>(*d, "coordIndex", {}),
                               geombounds::getField<MFVec3f>(*d, "displacements", {})};
  };
  add(skinBindingDeps_, humanoid);
  for (const char *field : {"skinCoord", "skinNormal", "skinBindingCoords", "skinBindingNormals"})
    add(skinBindingDeps_, geombounds::getNode(*humanoid, field).get());
  std::unordered_set<const X3DNode *> visited;
  auto visit = [&](auto &&self, const X3DNode *node) -> void {
    if (!node || !visited.insert(node).second) return;
    if (TransformSystem::isTransform(node)) add(skinPoseDeps_, node);
    if (dynamic_cast<const x3d::nodes::HAnimJoint *>(node) != nullptr) {
      add(skinBindingDeps_, node);
      skinBindFrames_[node] = skinBindFrame(*node);
    }
    forEachChildNode(*node, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &child) {
      if (field.x3dName == "displacers" && dynamic_cast<const x3d::nodes::HAnimJoint *>(node) != nullptr)
        addSkinDisplacer(child.get());
      if (field.x3dName == "children" || field.x3dName == "displacers" ||
          field.x3dName == "skeleton") self(self, child.get());
    });
  };
  for (const char *field : {"skeleton", "joints"}) {
    auto nodes = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(*humanoid, field, {});
    for (const auto &node : nodes) visit(visit, node.get());
  }
  // X3D 4.1 HAnimHumanoid.displacers deform skinCoord like Joint displacers.
  for (const auto &d : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
           *humanoid, "displacers", {}))
    if (d) addSkinDisplacer(d.get());
}

std::unordered_set<const X3DNode *> SceneExtractor::Impl::syncSkinChanges() {
  std::unordered_set<const X3DNode *> changed;
  const auto gen = ctx_.tickGeneration();
  if (skinSyncGen_ == gen) return changed;
  skinSyncGen_ = gen;
  if (skinBindingDeps_.empty()) return changed; // registerSkinDeps indexes every humanoid.
  const auto &dirty = ctx_.dirtyTracker();
  for (const X3DNode *node : dirty.changedNodes()) {
    const unsigned flags = dirty.flags(node);
    if (flags & (DirtyLocalTransform | DirtyField | DirtyChildren))
      if (auto it = skinPoseDeps_.find(node); it != skinPoseDeps_.end())
        changed.insert(it->second.begin(), it->second.end());
    bool bindingChanged = flags & (DirtyField | DirtyChildren);
    if (auto frame = skinBindFrames_.find(node);
        frame != skinBindFrames_.end() && (flags & DirtyLocalTransform)) {
      const auto current = skinBindFrame(*node);
      bindingChanged = bindingChanged || current != frame->second;
      frame->second = current;
    }
    if (auto payload = skinDisplacerInputs_.find(node);
        payload != skinDisplacerInputs_.end() && bindingChanged) {
      auto current = std::pair{
          geombounds::getField<MFInt32>(*node, "coordIndex", {}),
          geombounds::getField<MFVec3f>(*node, "displacements", {})};
      bindingChanged = current != payload->second;
      payload->second = std::move(current);
    }
    if (bindingChanged)
      if (auto it = skinBindingDeps_.find(node); it != skinBindingDeps_.end())
        for (const X3DNode *humanoid : it->second) {
          skinBindings_.erase(humanoid);
          changed.insert(humanoid);
        }
  }
  for (const X3DNode *humanoid : changed) ++skinVersions_[humanoid];
  return changed;
}

const std::vector<RenderItemId> & SceneExtractor::Impl::depsOf(const DepMap &m,
                                                         const X3DNode *n) {
  static const std::vector<RenderItemId> kEmpty;
  auto it = m.find(n);
  return it == m.end() ? kEmpty : it->second;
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

bool SceneExtractor::Impl::visibilityHintsChanged(const VisibilityInputs &inputs, LocalXfCache &cache) {
  // No per-item work for the common unlimited case, even during head motion.
  // A finite -> unlimited transition clears out-of-range hints.
  if (!inputs.anyLimit() && !visibility_.anyLimit()) return false;
  std::unordered_set<RenderItemId> moved;
  bool billboardEdited = false;
  for (const X3DNode *node : ctx_.dirtyTracker().changedNodes()) {
    const auto flags = ctx_.dirtyTracker().flags(node);
    if ((flags & (DirtyLocalTransform | DirtyWorldTransform)) ||
        ((flags & DirtyField) && dynamic_cast<const x3d::nodes::GeoOrigin *>(node) != nullptr)) {
      const auto &ids = depsOf(transformDeps_, node);
      moved.insert(ids.begin(), ids.end());
    }
    billboardEdited = billboardEdited ||
        ((flags & DirtyField) && dynamic_cast<const x3d::nodes::Billboard *>(node) != nullptr);
  }
  // Billboard edits can move child origins without ordinary TRS dirtiness.
  if (billboardEdited) moved.insert(viewDependentItems_.begin(), viewDependentItems_.end());
  auto changed = [&](RenderItemId id) {
    if (!liveIds_.count(id)) return false;
    const auto &rec = items_[id];
    // Static placements reuse their published world matrix on camera-only
    // ticks. Only changed frames / Billboard paths need recomposition.
    const Mat4 world = moved.count(id) || viewDependentItems_.count(id)
        ? worldAlongPath(rec.path, cache) : rec.worldTransform;
    return isBeyondVisibilityLimit(world, inputs, rec.path) != rec.beyondVisibilityLimit;
  };
  if (!(inputs == visibility_)) {
    for (RenderItemId id : liveIds_)
      if (changed(id)) return true;
  } else {
    for (RenderItemId id : moved)
      if (changed(id)) return true;
  }
  return false;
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
    walker.emplace(ctx_.cameraOf(layering::layerOfPath(path)), ctx_.surface());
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
  return meshOptions_.externalGeometryResolverWithContext ||
         meshOptions_.externalGeometryResolver;
}

ExternalGeometryResult SceneExtractor::Impl::resolveExternalGeometry(const X3DNode *geom) {
  ExternalGeometryRequest request{geom, baseUrlOf(geom), {}};
  if (resourceResolver_)
    request.resourceResolver = [resolver = resourceResolver_](const ResourceRequest &r) {
      return (*resolver)(r);
    };
  ExternalGeometryResult result;
  if (meshOptions_.externalGeometryResolverWithContext) {
    result = meshOptions_.externalGeometryResolverWithContext(request);
  } else {
    AssetResolver legacy;
    if (request.resourceResolver)
      legacy = [resolver = request.resourceResolver, base = request.baseUrl](
                   const std::string &url, AssetKind kind) {
        return resolver(ResourceRequest{url, base, kind, nullptr, {}});
      };
    result = meshOptions_.externalGeometryResolver(geom, std::move(legacy));
  }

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

void SceneExtractor::Impl::refreshGeometry(const X3DNode *geom, const GeometryChange &change,
                                     RenderDelta &delta, LocalXfCache &localXf) {
  evictMeshCache(geom);
  const auto version = advanceGeometryVersion(geom);
  // Resolved once per refresh and shared by every placement; null when the
  // resolver answered with no usable mesh.
  std::optional<ExternalGeometryResult> external;
  PackedMeshRef shared;
  auto packedMesh = [&]() -> const PackedMeshRef & {
    if (!external) {
      external = resolveExternalGeometry(geom);
      if (!external->mesh.empty())
        shared = std::make_shared<const PackedMesh>(std::move(external->mesh));
    }
    return shared;
  };
  // Keep the source's placement scope. A Coordinate affects every use, but
  // an HAnimSegment or HAnimSite displacer only affects uses inside it.
  for (RenderItemId id : change.items) {
    RenderItem &rec = items_[id];
    rec.geometry.contentVersion = version;
    if (rec.geometry_ext.is_packed()) {
      rec.geometry_ext.packed = packedMesh();
      if (!rec.geometry_ext.packed) {
        rec.geometry_ext.packed = std::make_shared<const PackedMesh>(); // stays non-null
        countGeometryRefusal(geom, external->status);
        if (liveIds_.count(id)) delta.removed.push_back(id);
      } else if (liveIds_.count(id)) {
        delta.updatedGeometry.push_back(id);
      } else {
        rec.worldTransform = worldAlongPath(rec.path, localXf);
        rec.beyondVisibilityLimit = isBeyondVisibilityLimit(rec.worldTransform, visibility_, rec.path);
        delta.added.push_back(id);
      }
      continue;
    }
    MeshRef mesh = cachedRawMesh(geom, nullptr, displacingCoordOwner(geom, rec.path));
    auto appearance = geombounds::getNode(*rec.path.back(), "appearance");
    if (appearance && geombounds::getNode(*appearance, "textureTransform")) {
      // Recompute the plan from the authored stage and mapping fields. The
      // published material's channels already address the previous bake.
      auto material = materialOf(appearance.get(), geom);
      for (auto *side = &material; side; side = side->backMaterial.get())
        enrichTextureRefs(side->textures, geom, appearance.get(), material.point.sprite);
      mesh = bakedMesh(geom, mesh, planTextureCoordinateBake(*mesh, material, appearance.get()));
    }
    setItemMesh(id, geom, std::move(mesh));
    if (rec.skin) {
      const auto *humanoid = rec.skin->binding->humanoid;
      rec.skin->binding = skinBinding(humanoid);
      rec.skin->poseVersion = skinVersions_[humanoid];
    }
    // §40: a ParticleSystem placement draws its particle frame; its own mesh
    // is empty unless it is the GEOMETRY template, and that never removes it.
    if (rec.mesh->indices.empty() && !rec.particles) {
      if (liveIds_.count(id)) delta.removed.push_back(id);
    } else if (liveIds_.count(id)) {
      delta.updatedGeometry.push_back(id);
    } else {
      // Activation advertises the complete record. Its frame and light
      // indices may have changed while the placement was absent.
      rec.worldTransform = worldAlongPath(rec.path, localXf);
      rec.beyondVisibilityLimit = isBeyondVisibilityLimit(rec.worldTransform, visibility_, rec.path);
      tagLights(rec, rec.path);
      delta.added.push_back(id);
    }
  }
  auto pending = unplacedGeometry_.find(geom);
  if (pending == unplacedGeometry_.end()) return;
  auto &placements = pending->second;
  auto retained = std::remove_if(placements.begin(), placements.end(), [&](const auto &placement) {
    bool affected = false;
    forEachGeometrySource(geom, placement.path, [&](const X3DNode *source) {
      affected = affected || change.sources.count(source) != 0;
    });
    if (!affected) return false;
    bool recognized = false;
    MeshRef mesh = cachedRawMesh(geom, &recognized, displacingCoordOwner(geom, placement.path));
    const bool packed = !recognized && hasExternalGeometryResolver();
    if (packed ? !packedMesh() : mesh->indices.empty()) {
      if (packed) countGeometryRefusal(geom, external->status);
      return false;
    }
    auto savedClips = std::move(activeClips_);
    const auto savedSkin = activeSkinHumanoid_;
    activeClips_ = placement.clips;
    activeSkinHumanoid_ = placement.skinHumanoid;
    if (packed)
      emitPacked(*placement.path.back(), placement.path, worldAlongPath(placement.path, localXf),
                 geom, packedMesh(), delta);
    else
      emit(*placement.path.back(), placement.path, worldAlongPath(placement.path, localXf), geom,
           std::move(mesh), delta);
    activeClips_ = std::move(savedClips);
    activeSkinHumanoid_ = savedSkin;
    unplacedPaths_.erase(placement.path);
    return true;
  });
  placements.erase(retained, placements.end());
  if (placements.empty()) unplacedGeometry_.erase(pending);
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

void SceneExtractor::Impl::refreshMaterial(RenderItemId id, RenderDelta &delta,
                                      std::unordered_set<RenderItemId> &geometrySeen) {
  RenderItem &rec = items_[id];
  if (rec.path.empty()) return;
  const X3DNode *shape = rec.path.back();
  auto appearance = geombounds::getNode(*shape, "appearance");
  const auto *geom = rec.geometry.node;
  rec.material = materialOf(appearance.get(), geom);
  // §31: shader parts, urls and author-field uniforms are appearance-subtree
  // fields, so a change to any of them re-selects and re-assembles here.
  rec.shaderProgram = shaderFor(appearance.get());
  // SFNode/MFNode edits take the replacementSnapshot path before this scalar
  // refresh. The appearance-subtree edges cannot change here, so preserve the
  // reverse index instead of erasing/re-adding this id across every dependency.
  // For one material shared by N placements that old teardown scanned an
  // N-element vector N times, even when only diffuseColor changed.
  // re-enrich + re-resolve the textures of the refreshed material so an
  // appearance-subtree change (a new ImageTexture url, a TextureProperties edit)
  // re-runs the resolver and re-derives the §18.4.8/9 descriptor surface. The
  // Authored UV transforms update the mesh; generated UV transforms update
  // the material descriptor. Both dependency channels are registered below.
  prepareMaterialTextures(rec.material, geom, appearance.get());
  if (geom && !rec.geometry_ext.is_packed() && appearance &&
      geombounds::getNode(*appearance, "textureTransform")) {
    auto raw = cachedRawMesh(geom, nullptr, displacingCoordOwner(geom, rec.path));
    auto mesh = bakedMesh(geom, raw, planTextureCoordinateBake(*raw, rec.material, appearance.get()));
    if (setItemMesh(id, geom, std::move(mesh))) {
      if (geometrySeen.insert(id).second) delta.updatedGeometry.push_back(id);
    }
  }
  if (rec.volume) rec.volume = volumeFor(*shape);
  rememberPendingMaterial(id);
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
    if (branch == PlacementBranch::Selection) selectionPlacements_[path] = child;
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
  visitPlacementChildren(n, here, path, eye, ctx_.forcedLodLevels(),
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
    unplacedGeometry_[geom].push_back({path, activeClips_, activeSkinHumanoid_});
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

void SceneExtractor::Impl::retireReverseIndices(RenderItemId id) {
  const RenderItem &rec = items_[id];
  if (rec.path.empty()) return;
  const X3DNode *shape = rec.path.back();
  // emit() indexes a volume's own subtree, otherwise the Shape's appearance.
  std::shared_ptr<X3DNode> appearance;
  if (!rec.volume) appearance = geombounds::getNode(*shape, "appearance");
  buildReverseIndices(id, rec.path, rec.geometry.node,
                      rec.volume ? shape : appearance.get());
}

void SceneExtractor::Impl::applyDepRetire() {
  if (!depRetire_) return;
  for (auto &[map, byNode] : *depRetire_)
    for (const auto &entry : byNode) { // not bound: clang 14 lambda capture
      const auto &ids = entry.second;
      auto it = map->find(entry.first);
      if (it == map->end()) continue;
      std::erase_if(it->second, [&](RenderItemId id) { return ids.count(id) != 0; });
      if (it->second.empty()) map->erase(it);
    }
  depRetire_.reset();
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
    // A baked variant needs the final normals even before any raw item read.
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
