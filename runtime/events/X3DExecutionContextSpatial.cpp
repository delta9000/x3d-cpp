// Host input, spatial queries and picking.

#include "execution_context/X3DExecutionContextDetail.hpp"
#include "DrawnRegion.hpp"
#include "Layering.hpp"
#include "NavigationMode.hpp"
#include "NavigationSystem.hpp"
#include "NodeKind.hpp"
#include "RecursionLimits.hpp"
#include "VisiblePlacements.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/NavigationInfo.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>
#include <stdexcept>

namespace x3d::runtime {

std::atomic<std::uint64_t> X3DExecutionContext::pickCalls_{0};

std::uint64_t X3DExecutionContext::pickCallCount() {
  return pickCalls_.load(std::memory_order_relaxed);
}

std::shared_ptr<const extract::Picture> X3DExecutionContext::pictureNow(const X3DNode *layer, const Ray &ray) const {
  if (!scene_ || (layer && !layering::ordinalOf(layerIndex().layerSet(), layer))) return nullptr;
  auto picture = std::make_shared<extract::Picture>(extract::Picture{cameraOf(layer)});
  if (layer != activeLayer()) return picture;
  // The host does not say which of its views the ray points into. Views from one
  // eye share their lines of sight, so prefer one with the ray in its picture.
  bool found = false;
  for (std::size_t view = 0; view < viewCount(); ++view) {
    const auto size = viewSurface(view);
    const auto region = DrawnRegion::ofLayer(layer, size.width, size.height);
    extract::Picture seen{cameraOf(layer, view), size.width, size.height, view};
    const auto sight = PointerSight::of(seen, region.layer, ray);
    if (!sight) continue;
    const bool inside = sight->within(region.layer);
    if (inside || !found) *picture = std::move(seen);
    if (inside) break;
    found = true;
  }
  return picture;
}

void X3DExecutionContext::setPointer(const Ray &worldRay) {
  auto &pointer = state_->pointer_;
  pointer.setRay(worldRay);
  pointer.pictured = activeLayer();
  pointer.picture = pictureNow(pointer.pictured, worldRay);
}

void X3DExecutionContext::setPointerLayerRays(std::vector<PointerState::LayerRay> rays,
                                              bool untilNextPointer) {
  // The camera can move before the ray is used.
  for (auto &ray : rays)
    if (!ray.picture) ray.picture = pictureNow(ray.layer, ray.ray);
  state_->pointer_.setLayerRays(std::move(rays), untilNextPointer);
}

void X3DExecutionContext::setPointerButton(bool down) { state_->pointer_.setButtonDown(down); }

void X3DExecutionContext::setPointerPresent(bool present) { state_->pointer_.setPresent(present); }

void X3DExecutionContext::setPointerScreen(float x, float y) { state_->pointer_.setScreen(x, y); }

void X3DExecutionContext::setPointerModifiers(unsigned modifiers) {
  state_->pointer_.setModifiers(modifiers);
}

void X3DExecutionContext::borrowPointer(std::optional<PointerState> state) {
  if (!state && state_->pointerReturning_) return;
  if (state) {
    state_->pointerReturning_ = false;
    state->edges.clear();
    state_->pointerBorrowed_ = std::move(state);
  } else if (state_->pointerBorrowed_ && state_->pointerBorrowed_->buttonDown) {
    // What the press holds is let go where the press is, not at the host's pointer.
    state_->pointerBorrowed_->setButtonDown(false);
    state_->pointerBorrowed_->edges.clear();
    state_->pointerReturning_ = true;
  } else {
    state_->returnPointer();
  }
}

bool X3DExecutionContext::pointerReturning() const { return state_->pointerReturning_; }

const PointerState &X3DExecutionContext::pointerState() const {
  return ticking_ ? state_->pointerTick_ : state_->pointer_;
}

KeyState &X3DExecutionContext::keys() { return state_->keys_; }

const KeyState &X3DExecutionContext::keys() const { return state_->keys_; }

bool X3DExecutionContext::pointerConsumedBySensor() const { return state_->pointerConsumedBySensor_; }

void X3DExecutionContext::setPointerConsumedBySensor(bool v) { state_->pointerConsumedBySensor_ = v; }

bool X3DExecutionContext::pointerReservedForNavigation() const {
  if (!(pointerState().modifiers & kModifierShift)) return false;
  const auto *info = dynamic_cast<const x3d::nodes::NavigationInfo *>(boundNavigationInfo());
  const auto *navigation = findSystem<NavigationSystem>();
  const auto mode = navigation ? navigation->effectiveMode(info) : resolveNavigationMode(info);
  return mode == NavigationMode::Explore;
}

Mat4 X3DExecutionContext::worldTransform(const X3DNode *n) const {
  return transforms_.worldTransform(n);
}

Mat4 X3DExecutionContext::worldTransformAny(const X3DNode *n) const {
  return transforms_.worldTransformAny(n);
}

Mat4 X3DExecutionContext::worldRotationAny(const X3DNode *n) const {
  return transforms_.worldRotationAny(n);
}

Mat4 X3DExecutionContext::worldTransformTracked(const X3DNode *n) const {
  return transforms_.worldTransformAny(n, &dirty_);
}

Mat4 X3DExecutionContext::worldTransformUnder(const X3DNode *parent, const X3DNode *n) const {
  return transforms_.worldTransformUnder(parent, n);
}

std::uint64_t X3DExecutionContext::transformRevision() const { return transforms_.revision(); }

std::uint64_t X3DExecutionContext::transformStructureRevision() const {
  return transforms_.structureRevision();
}

const std::vector<const X3DNode *> &X3DExecutionContext::sceneRoots() const {
  return transforms_.sceneRoots();
}

Aabb X3DExecutionContext::localBounds(const X3DNode *n) const {
  return bounds_.localBounds(n);
}

Aabb X3DExecutionContext::worldBounds(const X3DNode *n) const {
  return bounds_.localBounds(n).transformed(transforms_.worldTransformAny(n));
}

const ForcedLodLevels &X3DExecutionContext::forcedLodLevels(std::optional<std::size_t> view) const {
  return state_->hostViews_.levels(view);
}

void X3DExecutionContext::publishForcedLodLevels(ForcedLodLevels levels, std::optional<std::size_t> view) {
  state_->hostViews_.setLevels(std::move(levels), view);
}

Mat4 X3DExecutionContext::worldOf(const X3DNode *node) const { return pick_.worldOf(node); }

void X3DExecutionContext::setParticlePickSource(PickSystem::ParticleSource source) {
  state_->pick_.setParticleSource(std::move(source));
}

std::shared_ptr<const extract::MeshData> X3DExecutionContext::particlePickMesh(const X3DNode *system) const {
  return pick_.particleMesh(system);
}

void X3DExecutionContext::setTextBoundsMetrics(extract::FontMetrics metrics, extract::FontShaper shaper) {
  metrics = scopedFonts(std::move(metrics));
  shaper = scopedFonts(std::move(shaper));
  state_->pick_.setFontMetrics(metrics, shaper);
  state_->bounds_.setFontMetrics(std::move(metrics), std::move(shaper));
}

extract::FontScope X3DExecutionContext::fontScopeOf(const X3DNode *node) const {
  if (!scene_ || !node || scene_->expandedInlineScenes.empty()) return 0;
  if (state_->fontScopesTopology_ != sceneTopologyRevision_) {
    // The file of an InlineGeometry can hold a FontLibrary that is not in the scene.
    state_->fontScopes_.rebuild(*scene_, !scene_->expandedInlines.empty() ||
        std::any_of(sceneNodes_.begin(), sceneNodes_.end(),
            [](const X3DNode *n) { return hasNodeKind(n, kKindFontLibrary); }));
    state_->fontScopesTopology_ = sceneTopologyRevision_;
  }
  return state_->fontScopes_.of(node);
}

std::vector<extract::FontScope> X3DExecutionContext::fontScopeUsers(extract::FontScope scope) const {
  return state_->fontScopes_.usersOf(scope);
}

extract::FontMetrics X3DExecutionContext::scopedFonts(extract::FontMetrics metrics) const {
  // The layout knows the stub by its type, and it has no named fonts.
  if (!metrics || metrics.target_type() == extract::makeMonospaceStub().target_type()) return metrics;
  return [this, metrics = std::move(metrics)](const extract::FontKey &key) {
    const auto scope = fontScopeOf(key.node);
    if (scope == key.scope) return metrics(key);
    auto scoped = key;
    scoped.scope = scope;
    return metrics(scoped);
  };
}

extract::FontShaper X3DExecutionContext::scopedFonts(extract::FontShaper shaper) const {
  if (!shaper) return shaper;
  return [this, shaper = std::move(shaper)](const extract::TextShapingRequest &line) {
    auto scoped = line;
    scoped.scope = fontScopeOf(line.node);
    return shaper(scoped);
  };
}

void X3DExecutionContext::setPickMeshLimit(std::size_t positions) {
  state_->pick_.setMeshLimit(positions);
}

void X3DExecutionContext::setParticleBoundsSource(BoundsSystem::ParticleSource source) {
  state_->bounds_.setParticleSource(std::move(source));
}

void X3DExecutionContext::markBoundsChanged(X3DNode *n) {
  if (!n) return;
  dirty_.markDirty(n, DirtyBounds);
  state_->pick_.invalidateMeshes(n); // the geometry changed without a field write
}

Mat4 X3DExecutionContext::frameOf(const X3DNode *node) const {
  if (!layerIndex().hasScreenNodes()) return worldOf(node);
  std::vector<const X3DNode *> ancestors; // parent first
  const Mat4 plain = pick_.worldOf(node, &ancestors);
  if (!std::any_of(ancestors.begin(), ancestors.end(),
                   [](const X3DNode *n) { return layout::isLayoutFrame(n); }))
    return plain;
  extract::PathKey path(ancestors.rbegin(), ancestors.rend());
  path.push_back(node);
  return layoutPathFrame(path, node);
}

Aabb X3DExecutionContext::visibleSceneBounds() const {
  return visibleGeometryBounds(*this);
}

std::optional<std::vector<X3DExecutionContext::SoundInstance>>
X3DExecutionContext::visibleSoundInstances() const {
  if (!scene_) return std::nullopt;
  return runtime::visibleSoundInstances(*this);
}

Mat4 X3DExecutionContext::layoutPathFrame(const extract::PathKey &path, const X3DNode *node,
                                         const ViewEye *eye) const {
  const X3DNode *layer = layering::layerOfPath(path);
  const layout::FrameSource frames = frameSource();
  Mat4 m = pick_.liveWorld(path, eye ? eye->position : cameraWorldPosition(layer),
                          eye ? eye->up : cameraWorldUp(layer), &frames);
  if (TransformSystem::isTransform(node)) m = m * TransformSystem::localMatrix(node, geoProjection());
  return m;
}

Mat4 X3DExecutionContext::worldOf(const X3DNode *node, const extract::PathKey &viaPath) const {
  for (std::size_t i = viaPath.size(); i-- > 0;) {
    bool parent = false;
    forEachSceneChild(inlineScenes(), *viaPath[i], [&](const x3d::core::FieldInfo &,
                                      const std::shared_ptr<X3DNode> &c) {
      parent = parent || c.get() == node;
    });
    if (!parent) continue;
    extract::PathKey prefix(viaPath.begin(), viaPath.begin() + static_cast<std::ptrdiff_t>(i + 1));
    prefix.push_back(node);
    return layoutPathFrame(prefix, node);
  }
  return worldOf(node);
}

PickResult X3DExecutionContext::pick(const Ray &worldRay) const {
  pickCalls_.fetch_add(1, std::memory_order_relaxed);
  const layout::FrameSource frames = frameSource();
  return pick_.pickClosest(worldRay, bounds_, cameraWorldPosition(), cameraWorldUp(),
                           x3d::kMaxGraphWalkVisits, &transforms_, PickLayer{}, &frames,
                           std::array<const DirtyTracker *, 2>{&dirty_, &pendingDirty_});
}

PickResult X3DExecutionContext::pick(const Ray &worldRay, const X3DNode *layer,
                                     const extract::Picture *picture) const {
  pickCalls_.fetch_add(1, std::memory_order_relaxed);
  const layout::FrameSource frames = frameSource();
  return pick_.pickClosest(worldRay, bounds_, cameraWorldPosition(layer),
                           cameraWorldUp(layer), x3d::kMaxGraphWalkVisits, &transforms_,
                           PickLayer{true, layer, nullptr, picture, layer}, &frames,
                           std::array<const DirtyTracker *, 2>{&dirty_, &pendingDirty_});
}

PickResult X3DExecutionContext::pickForView(const Ray &worldRay, std::size_t index) const {
  const auto *eye = viewEye(index);
  if (!eye) throw std::out_of_range("view has no eye");
  pickCalls_.fetch_add(1, std::memory_order_relaxed);
  const auto frames = frameSource(index);
  return pick_.pickClosest(worldRay, bounds_, eye->position, eye->up,
                           kMaxGraphWalkVisits, &transforms_,
                           PickLayer{true, activeLayer(), &forcedLodLevels(index)}, &frames,
                           std::array<const DirtyTracker *, 2>{&dirty_, &pendingDirty_});
}

bool X3DExecutionContext::visitPicks(
    const Ray &worldRay, PickLayer layer, std::optional<std::size_t> view,
    const std::function<float(PickResult &&, const extract::PathKey &, std::size_t)> &visit) const {
  const auto *eye = view ? viewEye(*view) : nullptr;
  if (view && !eye) throw std::out_of_range("view has no eye");
  const auto *scope = layer.restrict ? layer.layer : activeLayer();
  const auto frames = frameSource(view);
  if (view && layer.picture && layer.picture->view != view) {
    // The caller names the view: what else the ray could point into does not count.
    const auto &size = frames.surface;
    if (PointerSight::of({frames.camera(scope), size.width, size.height},
                         DrawnRegion::ofLayer(scope, size.width, size.height).layer, worldRay))
      layer.picture = nullptr;
  }
  return pick_.visitHits(worldRay, bounds_, eye ? eye->position : cameraWorldPosition(scope),
                         eye ? eye->up : cameraWorldUp(scope), kMaxGraphWalkVisits, &transforms_,
                         layer, &frames, visit,
                         std::array<const DirtyTracker *, 2>{&dirty_, &pendingDirty_});
}

PickResult X3DExecutionContext::pickPointer() const {
  const PointerState &ps = pointerState();
  if (ps.layerRays.empty()) {
    pickCalls_.fetch_add(1, std::memory_order_relaxed);
    const layout::FrameSource frames = frameSource();
    PickLayer all;
    all.picture = ps.picture.get();
    all.pictured = ps.pictured;
    return pick_.pickClosest(ps.ray, bounds_, cameraWorldPosition(), cameraWorldUp(), x3d::kMaxGraphWalkVisits,
                             &transforms_, all, &frames,
                             std::array<const DirtyTracker *, 2>{&dirty_, &pendingDirty_});
  }
  for (auto it = ps.layerRays.rbegin(); it != ps.layerRays.rend(); ++it) {
    PickResult hit = pickPointerLayer(*it);
    if (hit.hit) return hit;
  }
  return {};
}

PickResult X3DExecutionContext::pickPointerLayer(const PointerState::LayerRay &bearing) const {
  if (!(bearing.pickDistance > 0)) return {};
  PickResult hit = pick(bearing.ray, bearing.layer, bearing.picture.get());
  return hit.distance <= bearing.pickDistance ? hit : PickResult{};
}

DrawnRegion X3DExecutionContext::pointerRegion(const X3DNode *layer, const extract::PathKey &path) const {
  const auto *picture = pointerState().pictureFor(layer);
  const auto size = surface();
  const bool sized = picture && picture->width > 0;
  return DrawnRegion::of(path, sized ? picture->width : size.width, sized ? picture->height : size.height);
}

std::optional<Ray> X3DExecutionContext::pointerRay(const X3DNode *layer, const DrawnRegion &region,
                                                   std::optional<std::size_t> view) const {
  const PointerState &pointer = pointerState();
  const Ray &ray = pointer.rayFor(layer);
  if (region.viewport == region.layer) return ray;
  extract::Picture picture;
  const auto *given = pointer.pictureFor(layer);
  if (view && given && given->view != view) {
    if (*view >= viewCount()) return std::nullopt;
    const auto size = viewSurface(view);
    picture = {cameraOf(layer, *view), size.width, size.height, view};
  } else if (given) {
    picture = *given;
  } else {
    // The layer can have left the scene since the caller found it.
    if (layer && !layering::ordinalOf(layerIndex().layerSet(), layer)) return std::nullopt;
    picture.camera = cameraOf(layer);
  }
  if (picture.width <= 0) {
    picture.width = surface().width;
    picture.height = surface().height;
  }
  const auto sight = PointerSight::of(picture, region.layer, ray);
  return sight ? sight->through(region) : std::nullopt;
}

PickResult X3DExecutionContext::collide(const Ray &worldRay, float maxDist,
                                        std::vector<X3DNode *> *groups) const {
  // A tick collides against writes that no propagation has seen yet.
  const std::array<const DirtyTracker *, 2> unsettled{&dirty_, &pendingDirty_};
  const auto *layer = activeLayer();
  const layout::FrameSource frames = frameSource();
  return pick_.castCollidable(worldRay, maxDist,
                              {cameraWorldPosition(layer), cameraWorldUp(layer), &frames}, groups,
                              kMaxGraphWalkVisits, layer, nullptr, &transforms_, unsettled);
}

PickResult X3DExecutionContext::collideAvatar(const AvatarSweep &sweep,
                                              std::vector<X3DNode *> *groups) const {
  const std::array<const DirtyTracker *, 2> unsettled{&dirty_, &pendingDirty_};
  const auto *layer = activeLayer();
  const layout::FrameSource frames = frameSource();
  return pick_.castCollidable(sweep.centerPath, sweep.travel,
                              {cameraWorldPosition(layer), cameraWorldUp(layer), &frames}, groups,
                              kMaxGraphWalkVisits, layer, &sweep, &transforms_, unsettled);
}

} // namespace x3d::runtime
