#include "extract/scene_extractor/SceneExtractorDetail.hpp"
#include "FieldRead.hpp"
#include "GeoMetadataSummary.hpp"
#include "GeoNodes.hpp"
#include "GeometryFields.hpp"
#include "HAnimSkinImpl.hpp"
#include "LocalFogSystem.hpp"
#include "MediaTimeSystem.hpp"
#include "PackedMeshView.hpp"
#include "RenderedTextureSystem.hpp"
#include "TextureExtract.hpp"
#include "TransformSystem.hpp"
#include "UrlRefreshSystem.hpp"
#include "Volume.hpp"
#include "X3DSceneBridge.hpp"
#include "x3d/nodes/Billboard.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/GeoMetadata.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TextureBackground.hpp"
#include "x3d/nodes/X3DBoundedObject.hpp"
#include "x3d/nodes/X3DGroupingNode.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/X3DNBodyCollidableNode.hpp"
#include "x3d/nodes/X3DNBodyCollisionSpaceNode.hpp"
#include "x3d/nodes/X3DShapeNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <iterator>

namespace x3d::runtime::extract {

// §35.2.3: a light illuminates only its own layer, global or not.
static bool sameLayer(const PathKey &light, const RenderItem &item) {
  return layering::layerOfPath(light) == layering::layerOfPath(item.path);
}

bool projectorApplies(const ProjectorDesc &p, const RenderItem &item) {
  // §18.4.7: a projector lights only the scene (main or RenderedTexture) it is in.
  if (p.renderedScene != item.renderedTexture || !sameLayer(p.scopePath, item)) return false;
  if (p.global || !p.scopeRoot) return true;
  return p.scopePath.size() <= item.path.size() &&
      std::equal(p.scopePath.begin(), p.scopePath.end(), item.path.begin());
}

FogDesc fogOfItem(const RenderItem &item, const FogDesc &bound,
                  const std::vector<LocalFogDesc> &localFogs) {
  if (item.localFog < 0 || item.localFog >= static_cast<int>(localFogs.size())) return bound;
  const LocalFogDesc &local = localFogs[static_cast<std::size_t>(item.localFog)];
  FogDesc fog;
  fog.color = local.color;
  fog.fogType = local.fogType;
  fog.visibilityRange = local.visibilityRange;
  fog.worldToFogDistance = local.worldToFogDistance;
  return fog;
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
  if (L.renderedScene != item.renderedTexture || !sameLayer(L.path, item)) return false;
  if (L.global || !L.scopeRoot) return true;
  return L.scopePath.size() <= item.path.size() &&
         std::equal(L.scopePath.begin(), L.scopePath.end(), item.path.begin());
}

bool GeoMetadataDesc::appliesToScene() const { return data.empty(); }

std::size_t SceneExtractor::itemCount() const { return impl_->items_.size(); }

const std::vector<RenderItemId> &SceneExtractor::placementOrder() const {
  return impl_->order_.ids();
}

void SceneExtractor::visiblePlacements(std::span<const ViewVolume> views,
                                       std::span<std::uint16_t> masks) const {
  const bool posesDelivered = impl_->lastDeltaGen_ == context().tickGeneration();
  impl_->placementVisibility_.query(*this, impl_->liveIds_, posesDelivered, views, masks);
}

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
  return impl_->items_.at(id).lights.indices();
}

const std::vector<LightDesc> &SceneExtractor::snapshotLights() const { return impl_->lights_; }

std::shared_ptr<const LightFrame> SceneExtractor::lightFrame() { return impl_->lightFrame(); }

const std::vector<LocalFogDesc> &SceneExtractor::snapshotLocalFogs() const {
  return impl_->localFogs_;
}

const X3DExecutionContext &SceneExtractor::context() const { return impl_->ctx_; }
const Scene &SceneExtractor::scene() const { return impl_->scene_; }

static bool headlightOf(const X3DNode *nav) {
  return !nav || geombounds::getField<bool>(*nav, "headlight", true);
}

bool SceneExtractor::headlight() const { return headlightOf(context().boundNavigationInfo()); }

CameraDesc SceneExtractor::camera() const { return camera(context().activeLayer()); }
CameraDesc SceneExtractor::camera(const X3DNode *layer) const {
  return impl_->published_.handOut(
      layer, context().cameraOf(layer, impl_->viewIndex_.value_or(0)));
}

std::vector<LightDesc> SceneExtractor::lights() const { return lights(nullptr); }
std::vector<LightDesc> SceneExtractor::lights(const X3DNode *texture) const {
  return impl_->lights(texture);
}

std::vector<ProjectorDesc> SceneExtractor::projectors() { return impl_->projectors(); }

std::vector<EnvironmentLightDesc> SceneExtractor::environmentLights() {
  return impl_->environmentLights();
}
SceneExtractor::ProjectedLightRevisions SceneExtractor::projectedLightRevisions() {
  return impl_->projectedLightRevisions();
}

FogDesc SceneExtractor::fog() const { return fog(context().activeLayer()); }
FogDesc SceneExtractor::fog(const X3DNode *layer) const {
  return impl_->published_.handOut(layer, impl_->currentFog(layer));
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

std::vector<TextureLoad> SceneExtractor::takeTextureLoads() {
  return impl_->textures_.takeLoads();
}

std::optional<TextureResolveStatus> SceneExtractor::probeTextureDecode(
    const std::shared_ptr<X3DNode> &texture, const std::string &url) {
  auto &impl = *impl_;
  if (!texture || !impl.textures_.canDecode()) return std::nullopt;
  TextureRef ref;
  ref.sourceNode = texture;
  if (dynamic_cast<const nodes::ImageTexture3D *>(texture.get()))
    ref.source = TextureRef::Source::Tex3D;
  impl.baseUrls_.assign(ref, impl.scene_);
  return impl.textures_.probe(ref, url);
}

// Which normals a skin item deforms (ADR-0055). `sourceNormals` names one
// normal per binding source when every corner of a source shares it, so the
// CPU path skins sources and gathers; otherwise each corner is skinned.
struct SceneExtractor::SkinNormals {
  bool skin = false;
  bool authored = false;
  const std::vector<SFVec3f> *sourceNormals = nullptr;
};

SceneExtractor::SkinNormals SceneExtractor::skinNormalsOf(const RenderItem &rec) const {
  const auto &mesh = *rec.mesh;
  const auto &binding = *rec.skin->binding;
  SkinNormals result;
  result.authored = !binding.bindNormals.empty() &&
                    mesh.sourceNormalIndex.size() == mesh.positions.size() &&
                    binding.humanoid && rec.geometry.node &&
                    hanim::detail::usesSkinNormal(*binding.humanoid, *rec.geometry.node);
  result.skin = mesh.normals.size() == mesh.positions.size() &&
                mesh.sourceCoordIndex.size() == mesh.positions.size() &&
                (result.authored || mesh.hasNormals);
  const auto count = binding.bindPositions.size();
  if (result.skin && count < mesh.normals.size()) {
    if (result.authored) {
      if (binding.bindNormals.size() == count && mesh.sourceNormalIndex == mesh.sourceCoordIndex)
        result.sourceNormals = &binding.bindNormals;
    } else {
      result.sourceNormals = impl_->meshes_.skinNormals(rec.geometry.node, rec.mesh, count);
    }
  }
  return result;
}

MeshData SceneExtractor::deformedMesh(RenderItemId id) const {
  const RenderItem &rec = item(id);
  const auto &mesh = *rec.mesh;
  if (!rec.skin || rec.skin->binding->empty()) return mesh;
  const auto &binding = *rec.skin->binding;
  MeshData out = withoutSkinnedStreams(mesh);
  const auto pose = hanim::evaluatePose(binding, context().geoProjection());
  const auto [skinNormals, authored, sourceNormals] = skinNormalsOf(rec);
  std::vector<SFVec3f> positions, normals;
  if (sourceNormals) normals = *sourceNormals;
  hanim::detail::deformSources(binding, pose, positions, sourceNormals ? &normals : nullptr);
  // Corners without a skinned source keep the mesh's own vector.
  const auto gather = [&](const std::vector<SFVec3f> &source, const std::vector<SFVec3f> &rest,
                          std::vector<SFVec3f> &corners) {
    corners.resize(rest.size());
    const auto indexed = std::min(rest.size(), mesh.sourceCoordIndex.size());
    const std::uint32_t *index = mesh.sourceCoordIndex.data();
    const SFVec3f *from = source.data();
    const std::size_t sources = source.size();
    SFVec3f *to = corners.data();
    for (std::size_t i = 0; i < indexed; ++i) to[i] = index[i] < sources ? from[index[i]] : rest[i];
    std::copy(rest.begin() + std::ptrdiff_t(indexed), rest.end(), to + indexed);
  };
  gather(positions, mesh.positions, out.positions);
  if (sourceNormals) gather(normals, mesh.normals, out.normals);
  else out.normals = mesh.normals;
  // Remaining corner normals follow the influences of the corner's
  // coordinate, even when two corners share a normal (ADR-0055).
  if (skinNormals && !sourceNormals) {
    std::vector<Mat4> normalPalette;
    normalPalette.reserve(pose.palette.size());
    for (const auto &matrix : pose.palette)
      normalPalette.push_back(hanim::detail::inverseTranspose(matrix));
    for (std::size_t i = 0; i < out.normals.size(); ++i) {
      const bool bound = authored && mesh.sourceNormalIndex[i] < binding.bindNormals.size();
      out.normals[i] = hanim::detail::deformDirectionWithCoordinate(
          binding, normalPalette, mesh.sourceCoordIndex[i],
          bound ? binding.bindNormals[mesh.sourceNormalIndex[i]] : mesh.normals[i]);
    }
  }
  // Tangents (X3D 4.1) follow the surface: skinned by the palette itself,
  // keeping the authored bitangent sign in w.
  out.tangents = mesh.tangents;
  if (out.hasTangents && mesh.sourceCoordIndex.size() == out.tangents.size()) {
    for (std::size_t i = 0; i < out.tangents.size(); ++i) {
      const SFVec4f &t = mesh.tangents[i];
      const SFVec3f d = hanim::detail::deformDirectionWithCoordinate(
          binding, pose.palette, mesh.sourceCoordIndex[i], SFVec3f{t.x, t.y, t.z});
      out.tangents[i] = SFVec4f{d.x, d.y, d.z, t.w};
    }
  }
  return out;
}

SceneExtractor::SkinStream SceneExtractor::skinStream(RenderItemId id) const {
  const RenderItem &rec = item(id);
  SkinStream out;
  if (!rec.skin || !rec.mesh || rec.skin->binding->empty()) return out;
  out.binding = rec.skin->binding;
  const auto &mesh = *rec.mesh;
  const auto &binding = *out.binding;
  const auto [skinNormals, authored, sourceNormals] = skinNormalsOf(rec);
  const auto count = binding.bindPositions.size();
  out.cornerSource.assign(mesh.positions.size(), kKeepCorner);
  for (std::size_t i = 0; i < mesh.positions.size() && i < mesh.sourceCoordIndex.size(); ++i)
    if (mesh.sourceCoordIndex[i] < count) out.cornerSource[i] = mesh.sourceCoordIndex[i];
  if (!skinNormals) return out;
  // The same normal each branch of deformedMesh skins for the corner.
  out.cornerNormal = mesh.normals;
  for (std::size_t i = 0; i < out.cornerNormal.size(); ++i) {
    const auto coord = mesh.sourceCoordIndex[i];
    if (sourceNormals) {
      if (coord < count) out.cornerNormal[i] = (*sourceNormals)[coord];
    } else if (authored && mesh.sourceNormalIndex[i] < binding.bindNormals.size()) {
      out.cornerNormal[i] = binding.bindNormals[mesh.sourceNormalIndex[i]];
    }
  }
  return out;
}

SceneExtractor::SkinFrame SceneExtractor::skinFrame(RenderItemId id) const {
  const RenderItem &rec = item(id);
  SkinFrame out;
  if (!rec.skin || rec.skin->binding->empty()) return out;
  const auto &binding = *rec.skin->binding;
  auto pose = hanim::evaluatePose(binding, context().geoProjection());
  out.normalPalette.reserve(pose.palette.size());
  for (const auto &matrix : pose.palette)
    out.normalPalette.push_back(hanim::detail::inverseTranspose(matrix));
  if (!binding.displacers.empty()) {
    const auto count = binding.bindPositions.size();
    out.preOffset.assign(count, SFVec3f{0, 0, 0});
    out.postOffset.assign(count, SFVec3f{0, 0, 0});
    for (std::size_t d = 0; d < binding.displacers.size() && d < pose.displacerWeight.size(); ++d) {
      if (pose.displacerWeight[d] == 0) continue;
      const auto &item = binding.displacers[d];
      const bool humanoid = item.joint == hanim::JointDisplacer::kHumanoid;
      if (!humanoid && item.joint >= pose.jointMatrix.size()) continue;
      for (std::size_t k = 0; k < item.index.size() && k < item.displacement.size(); ++k) {
        if (item.index[k] >= count) continue;
        if (humanoid)
          out.preOffset[item.index[k]] = vec3::add(
              out.preOffset[item.index[k]], vec3::scale(item.displacement[k], pose.displacerWeight[d]));
        else
          out.postOffset[item.index[k]] = vec3::add(
              out.postOffset[item.index[k]],
              vec3::scale(pose.jointMatrix[item.joint].transformDirection(item.displacement[k]),
                          pose.displacerWeight[d]));
      }
    }
  }
  hanim::detail::deformSources(binding, pose, out.posedPositions, nullptr);
  out.palette = std::move(pose.palette);
  return out;
}

Mat4 SceneExtractor::entryMatrixOf(const X3DNode *n) const {
  auto it = impl_->entryMatrix_.find(n);
  return it == impl_->entryMatrix_.end() ? Mat4::identity() : it->second;
}

std::shared_ptr<const LightFrame> SceneExtractor::Impl::lightFrame() {
  const bool sameSets = lightFrame_ && !lightFrameDirty_;
  if (sameSets && (!lightValuesDirty_ || lightFrame_->lights == lights_)) {
    lightValuesDirty_ = false;
    return lightFrame_;
  }
  lightFrameDirty_ = lightValuesDirty_ = false;
  if (sameSets) {
    auto moved = std::make_shared<LightFrame>(*lightFrame_);
    moved->lights = lights_;
    moved->revision = ++lightFrameRevision_;
    lightFrame_ = std::move(moved);
    return lightFrame_;
  }
  auto frame = std::make_shared<LightFrame>();
  frame->lights = lights_;
  frame->setOf.assign(items_.size(), LightFrame::kNoSet);
  std::map<std::vector<std::uint32_t>, std::uint32_t> index;
  std::unordered_map<const void *, std::uint32_t> seen; // by shared set
  for (RenderItemId id = 0; id < items_.size(); ++id) {
    if (!liveIds_.count(id)) continue;
    const auto &indices = items_[id].lights.indices();
    const auto [known, first] = seen.try_emplace(&indices);
    if (!first) {
      frame->setOf[id] = known->second;
      continue;
    }
    std::vector<std::uint32_t> set;
    set.reserve(indices.size());
    for (std::size_t li : indices) set.push_back(static_cast<std::uint32_t>(li));
    auto [it, inserted] =
        index.try_emplace(std::move(set), static_cast<std::uint32_t>(frame->sets.size()));
    if (inserted) frame->sets.push_back(it->first);
    frame->setOf[id] = known->second = it->second;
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

// A host reads projectors() and environmentLights() after every delta, so only
// the paths to such nodes are walked.
std::vector<ProjectorDesc> SceneExtractor::Impl::projectors() {
  if (censusCurrent() && census_.projectorPaths.nodes.empty()) return {};
  LightSystem ls = lightSystem();
  WalkBudget budget(meshOptions_.maxWalkVisits);
  std::vector<ProjectorDesc> out = ls.collectProjectors(
      scene_, ctx_.geoProjection(), budget, eyeWorld(),
      upWorld());
  for (ProjectorDesc &p : out) {
    std::vector<TextureRef> refs{std::move(p.texture)};
    resolveTextures(refs);
    textures_.recordLoads(refs, ctx_); // ImageTexture width/height -> aspectRatio output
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
  if (censusCurrent() && census_.environmentPaths.nodes.empty()) return {};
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

SceneExtractor::ProjectedLightRevisions SceneExtractor::Impl::projectedLightRevisions() {
  const auto sameScope = [](const auto &a, const auto &b) {
    return a.global == b.global && a.scopeRoot == b.scopeRoot && a.scopePath == b.scopePath &&
           a.renderedScene == b.renderedScene;
  };
  const auto compare = [](auto current, auto &last, std::uint64_t &values,
                          std::uint64_t &bindings, const auto &sameBindings) {
    if (current == last) return;
    ++values;
    if (!std::ranges::equal(current, last, sameBindings)) ++bindings;
    last = std::move(current);
  };
  auto &revisions = projectedLightRevisions_;
  compare(projectors(), comparedProjectors_, revisions.projectors, revisions.projectorBindings,
          [&](const ProjectorDesc &a, const ProjectorDesc &b) {
            return sameScope(a, b) && a.texture == b.texture;
          });
  compare(environmentLights(), comparedEnvironmentLights_, revisions.environmentLights,
          revisions.environmentLightBindings,
          [&](const EnvironmentLightDesc &a, const EnvironmentLightDesc &b) {
            return sameScope(a, b) && a.path == b.path &&
                   a.hasDiffuseCoefficients() == b.hasDiffuseCoefficients() &&
                   a.diffuseTexture == b.diffuseTexture && a.specularTexture == b.specularTexture;
          });
  return revisions;
}

BackgroundDesc SceneExtractor::background() const {
  impl_->published_.publishBackground(impl_->computeBackground(context().activeLayer()));
  return impl_->published_.takeBackground();
}

BackgroundDesc SceneExtractor::currentBackground() const {
  impl_->published_.publishBackground(impl_->computeBackground(context().activeLayer()));
  return impl_->published_.peekBackground();
}

BackgroundDesc SceneExtractor::background(const X3DNode *layer) const {
  if (layer == context().activeLayer()) return background();
  return impl_->published_.handOut(layer, impl_->computeBackground(layer));
}

BackgroundDesc SceneExtractor::Impl::computeBackground(const X3DNode *layer) const {
  const X3DNode *b = ctx_.boundBackground(layer);
  return backgroundOf(b, b ? ctx_.worldRotationAny(b) : Mat4::identity());
}

BackgroundDesc SceneExtractor::Impl::backgroundOf(const X3DNode *b, Mat4 orientation) const {
  BackgroundDesc bg;
  if (b) {
    bg.node = b;
    if (orthonormalizeRotation(orientation)) bg.orientation = orientation; // else not finite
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
    const std::string backgroundBase = textured ? baseUrls_.configured() : baseUrlOf(b);
    for (int i = 0; i < 6; ++i) {
      if (textured) {
        *faces[i] = matsys::refOf(geombounds::getNode(*b, (std::string(names[i]) + "Texture").c_str()),
                          TextureRef::Slot::BaseColor);
      } else {
        faces[i]->source = TextureRef::Source::Url;
        faces[i]->url = geombounds::getField<MFString>(*b, (std::string(names[i]) + "Url").c_str(), {});
      }
      baseUrls_.assign(*faces[i], scene_);
      if (!textured) faces[i]->baseUrl = backgroundBase;
    }
    std::vector<TextureRef> refs;
    refs.reserve(6);
    for (TextureRef *face : faces) refs.push_back(std::move(*face));
    // Faces already carry their base: a Background's own provenance, or a
    // TextureBackground child's. Skip resolveTextures(), which would
    // overwrite the Background base with its face nodes' (none).
    textures_.resolve(refs, ctx_);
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
      d.background = backgroundOf(bg->back(), rotationAlong(*bg));
    d.background = published_.handOut(t, std::move(d.background));
    if (auto f = findInRenderedScene(t, [](const X3DNode &n) { return n.nodeTypeName() == "Fog"; }))
      d.fog = fogOf(f->back(), frameAlong(*f));
    d.fog = published_.handOut(t, d.fog);
    if (auto nav = findInRenderedScene(
            t, [](const X3DNode &n) { return n.nodeTypeName() == "NavigationInfo"; }))
      d.headlight = headlightOf(nav->back());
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

// Calls `visit` for each reference to a generated cube map in the item's
// materials, MultiTexture stages and shader fields, until one returns true.
template <typename Visit>
static bool anyGeneratedCube(const std::vector<TextureRef> &refs, const Visit &visit) {
  return std::ranges::any_of(refs, [&](const TextureRef &r) {
    return (r.generatedCube.node && visit(r.generatedCube)) || anyGeneratedCube(r.multiStages, visit);
  });
}

template <typename Visit>
static bool anyGeneratedCube(const RenderItem &item, const Visit &visit) {
  if (anyGeneratedCube(item.material.textures, visit)) return true;
  if (item.material.backMaterial && anyGeneratedCube(item.material.backMaterial->textures, visit))
    return true;
  return item.shaderProgram &&
         std::ranges::any_of(item.shaderProgram->fields, [&](const auto &field) {
           return anyGeneratedCube(field.textures, visit);
         });
}

void SceneExtractor::Impl::indexCubeUser(RenderItemId id) {
  if (anyGeneratedCube(items_[id], [](const auto &) { return true; })) cubeUsers_.insert(id);
  else if (!cubeUsers_.empty()) cubeUsers_.erase(id);
}

std::vector<GeneratedCubeMapDesc> SceneExtractor::Impl::generatedCubeMaps() {
  std::vector<GeneratedCubeMapDesc> out;
  // The entry of a cube, and whether this call made it.
  const auto entry = [&](const TextureRef::GeneratedCube &g) {
    const auto it = std::ranges::find(out, g.node, &GeneratedCubeMapDesc::node);
    if (it != out.end()) return std::pair{&*it, false};
    GeneratedCubeMapDesc d;
    d.node = g.node;
    d.update = g.update;
    d.size = g.size;
    d.render = g.update != "NONE";
    out.push_back(std::move(d));
    return std::pair{&out.back(), true};
  };
  // EnvironmentLights draw their cubes from their own origin.
  if (!censusCurrent() || (census_.generatedCubes && !census_.environmentPaths.nodes.empty())) {
    LightSystem ls = lightSystem();
    WalkBudget budget(meshOptions_.maxWalkVisits);
    for (const EnvironmentLightDesc &L : ls.collectEnvironmentLights(
             scene_, ctx_.geoProjection(), budget, eyeWorld(), upWorld()))
      for (const TextureRef *r : {&L.diffuseTexture, &L.specularTexture})
        if (r->generatedCube.node)
          if (const auto [d, added] = entry(r->generatedCube); added) d->worldOrigin = L.worldOrigin;
  }
  std::vector<RenderItemId> users;
  std::ranges::copy_if(cubeUsers_, std::back_inserter(users),
                       [&](RenderItemId id) { return liveIds_.contains(id); });
  std::ranges::sort(users, {}, [&](RenderItemId id) { return order_.rank(id); });
  for (RenderItemId id : users) {
    const RenderItem &it = items_[id];
    anyGeneratedCube(it, [&](const TextureRef::GeneratedCube &g) {
      const auto [d, added] = entry(g);
      if (added) d->worldOrigin = it.worldTransform.transformPoint({0.0f, 0.0f, 0.0f});
      if (d->users.empty() || d->users.back() != id) d->users.push_back(id);
      return false;
    });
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
    d.scopes = context().fontScopeUsers(context().fontScopeOf(n));
    if (const auto *refresh = context().findSystem<UrlRefreshSystem>())
      d.refreshGeneration = refresh->generation(n);
    out.push_back(std::move(d));
  }
  return out;
}

std::vector<MovieDesc> SceneExtractor::movies() const {
  std::vector<MovieDesc> out;
  const auto *media = context().findSystem<MediaTimeSystem>();
  if (!media) return out;
  const auto *refresh = context().findSystem<UrlRefreshSystem>();
  out.reserve(media->movies().size());
  for (nodes::MovieTexture *movie : media->movies()) {
    MovieDesc d;
    d.node = movie;
    if (movie->getLoad()) d.urls = movie->getUrl();
    d.baseUrl = impl_->baseUrlOf(movie);
    if (refresh) {
      d.refreshGeneration = refresh->generation(movie);
      d.refresh = refresh->refreshTick(movie);
    }
    d.time = media->movieFrameTime(*movie);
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
  if (!found) return published_.handOut(texture, ctx_.cameraOf(ctx_.activeLayer()));
  const X3DNode *vp = found->back();
  const auto nav = findInRenderedScene(
      texture, [](const X3DNode &n) { return n.nodeTypeName() == "NavigationInfo"; });
  CameraDesc cam;
  cam.viewMatrix = (frameAlong(*found) * ctx_.viewpointLocalPose(*vp)).inverse();
  X3DExecutionContext::applyViewpointProjection(cam, vp, nav ? nav->back() : nullptr);
  return published_.handOut(texture, cam);
}

Mat4 SceneExtractor::Impl::frameAlong(const PathKey &path) const {
  Mat4 world = Mat4::identity();
  for (const X3DNode *n : path)
    if (TransformSystem::isTransform(n))
      world = world * TransformSystem::localMatrix(n, ctx_.geoProjection());
  return world;
}

Mat4 SceneExtractor::Impl::rotationAlong(const PathKey &path) const {
  Mat4 world = Mat4::identity();
  for (const X3DNode *n : path)
    if (TransformSystem::isTransform(n))
      world = world * TransformSystem::localRotation(n, ctx_.geoProjection());
  return world;
}

LightSystem SceneExtractor::Impl::lightSystem() const {
  LightSystem ls;
  ls.forcedLodLevels = &ctx_.forcedLodLevels(viewIndex_);
  ls.placementEye = [this](const PathKey &path) { return eyeWorld(path); };
  ls.placementFrame = [this](const X3DNode &n, const Mat4 &above, const PathKey &path) {
    Mat4 local;
    return placementFrame(&n, above, path, local);
  };
  if (censusCurrent()) {
    ls.lightPaths = &census_.lightPaths.nodes;
    ls.environmentPaths = &census_.environmentPaths.nodes;
    ls.projectorPaths = &census_.projectorPaths.nodes;
    ls.renderedTextures = census_.renderedTextures;
  }
  return ls;
}

LocalFogSystem SceneExtractor::Impl::localFogSystem() const {
  LocalFogSystem fog;
  fog.forcedLodLevels = &ctx_.forcedLodLevels(viewIndex_);
  fog.placementEye = [this](const PathKey &path) { return eyeWorld(path); };
  fog.placementFrame = [this](const X3DNode &n, const Mat4 &above, const PathKey &path) {
    Mat4 local;
    return placementFrame(&n, above, path, local);
  };
  return fog;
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

Aabb SceneExtractor::localBounds(RenderItemId id) const {
  const RenderItem &it = item(id);
  if (it.particles) return context().localBounds(it.path.back());
  if (it.geometry_ext.is_packed()) {
    // A resolver may fill PackedMesh::bounds; otherwise read the slab.
    const PackedMeshRef &packed = it.geometry_ext.packed;
    return packed->bounds.empty ? impl_->meshBoxes_.of(packed) : packed->bounds;
  }
  return impl_->meshBoxes_.of(it.mesh);
}

Aabb SceneExtractor::sceneWorldBounds() const {
  Aabb out; // empty == union identity.
  for (RenderItemId id : impl_->liveIds_) {
    const RenderItem &it = impl_->items_[id];
    if (it.renderedTexture) continue; // drawn into a texture, not the world
    // Not the live particles: they move every tick, and so would a fitted camera.
    const Aabb local = it.particles ? impl_->meshBoxes_.of(it.mesh) : localBounds(id);
    if (!local.empty) out.unionWith(local.transformed(it.worldTransform));
  }
  return out;
}

bool SceneExtractor::visitVisiblePlacements(const VisiblePlacementVisitor &visit) const {
  return runtime::visitVisiblePlacements(
      context(), visit,
      {.scene = &scene(),
       .view = impl_->viewIndex_,
       .eye = impl_->selectedEye_ ? &*impl_->selectedEye_ : nullptr,
       .budget = WalkBudget(meshOptions().maxWalkVisits, &meshOptions().budget)});
}

// Hosts ask every frame, so a scene without a displayed box skips the walk.
bool SceneExtractor::Impl::displaysBoundingBox() const {
  if (const auto revision = ctx_.sceneTopologyRevision(); boxFlagsRevision_ != revision) {
    boxFlags_.clear();
    x3d::runtime::detail::forEachNode(scene_, [&](const X3DNode *n) {
      const auto note = [&](const auto *node) {
        if (node) boxFlags_.push_back(&node->getBboxDisplay());
        return node != nullptr;
      };
      // The classes that hold a bboxDisplay of their own, before the X3DBoundedObject some derive from.
      note(dynamic_cast<const nodes::X3DShapeNode *>(n)) ||
          note(dynamic_cast<const nodes::X3DGroupingNode *>(n)) ||
          note(dynamic_cast<const nodes::X3DVolumeDataNode *>(n)) ||
          note(dynamic_cast<const nodes::X3DNBodyCollidableNode *>(n)) ||
          note(dynamic_cast<const nodes::X3DNBodyCollisionSpaceNode *>(n)) ||
          note(dynamic_cast<const nodes::X3DBoundedObject *>(n));
    });
    boxFlagsRevision_ = revision;
  }
  return std::any_of(boxFlags_.begin(), boxFlags_.end(), [](const SFBool *flag) { return *flag; });
}

std::vector<BoundingBoxDisplayDesc> SceneExtractor::Impl::boundingBoxDisplays() const {
  if (!displaysBoundingBox()) return {};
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

ViewportFractions SceneExtractor::viewportOf(const X3DNode *layer) {
  if (layer)
    if (const auto vp = geombounds::getNode(*layer, "viewport")) return Impl::viewportFractionsOf(*vp);
  return {};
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
    d.viewport = viewportOf(layer);
    d.camera = camera(layer);
    d.background = background(layer);
    d.fog = fog(layer);
    d.navigationInfo = context().boundNavigationInfo(layer);
    d.headlight = headlightOf(d.navigationInfo);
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

} // namespace x3d::runtime::extract
