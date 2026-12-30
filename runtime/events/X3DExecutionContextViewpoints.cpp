#include "execution_context/X3DExecutionContextDetail.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "RecursionLimits.hpp"
#include "ViewDependentSystem.hpp"
#include "x3d/nodes/OrthoViewpoint.hpp"
#include "x3d/nodes/Viewpoint.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <unordered_map>

namespace x3d::runtime {

ViewpointMarks &X3DExecutionContext::viewpointMarks() { return state_->viewpointMarks_; }

void X3DExecutionContext::setHeadPose(const SFVec3f &pos, const SFRotation &ori) {
  for (const float v : {pos.x, pos.y, pos.z, ori.x, ori.y, ori.z, ori.angle})
    if (!std::isfinite(v)) throw std::invalid_argument("head pose must be finite");
  state_->head_.set(pos, ori);
}

bool X3DExecutionContext::isUnboundLayoutLayer(const X3DNode *layer) const {
  return layer && layer->nodeTypeName() == "LayoutLayer" && !boundViewpoint(layer);
}

const ViewpointPaths::NodeSet *
ViewpointPaths::nodes(std::uint64_t topology, const std::vector<std::weak_ptr<X3DNode>> &roots,
                      const ProtoPeersByPrimary &peers, const Scene::InlineScenes &inlines) {
  if (valid_ && topology_ == topology) return whole_ ? nullptr : &nodes_;
  nodes_.clear();
  whole_ = false;
  enum class Mark : std::uint8_t { Open, Leads, Empty };
  std::unordered_map<const X3DNode *, Mark> marks;
  const auto walk = [&](auto &self, const X3DNode *node, std::size_t depth) -> bool {
    if (!node || whole_) return false;
    const auto [mark, first] = marks.emplace(node, Mark::Open);
    if (!first || depth >= kMaxNestingDepth) {
      whole_ = whole_ || mark->second == Mark::Open;
      return mark->second == Mark::Leads;
    }
    bool leads = dynamic_cast<const x3d::nodes::X3DViewpointNode *>(node) != nullptr;
    forEachSceneChild(inlines, *node, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) {
      leads = self(self, child.get(), depth + 1) || leads;
    });
    if (const auto placed = peers.find(node); placed != peers.end())
      for (const auto *peer : placed->second) leads = self(self, peer, depth + 1) || leads;
    marks[node] = leads ? Mark::Leads : Mark::Empty;
    if (leads) nodes_.insert(node);
    return leads;
  };
  for (const auto &root : roots) (void)walk(walk, root.lock().get(), 0);
  topology_ = topology;
  valid_ = true;
  return whole_ ? nullptr : &nodes_;
}

std::vector<ViewpointDesc> X3DExecutionContext::viewpoints() {
  return viewpoints(activeLayer());
}

void X3DExecutionContext::setSurface(const layout::Surface &surface) { state_->surface_ = surface; }

const layout::Surface &X3DExecutionContext::surface() const { return state_->surface_; }

layout::Surface X3DExecutionContext::viewSurface(std::optional<std::size_t> index) const {
  return index ? state_->hostViews_.surface(*index, surface()) : surface();
}

layout::FrameSource X3DExecutionContext::frameSource(std::optional<std::size_t> index) const {
  return {[this, view = index.value_or(0)](const X3DNode *layer) { return cameraOf(layer, view); },
          viewSurface(index)};
}

Mat4 X3DExecutionContext::viewMatrix(const X3DNode *layer) const {
  return cameraPose(layer).inverse();
}

SFVec3f X3DExecutionContext::cameraWorldPosition(const X3DNode *layer) const {
  return cameraPose(layer).transformPoint(SFVec3f{0, 0, 0});
}

SFVec3f X3DExecutionContext::cameraWorldUp(const X3DNode *layer) const {
  return cameraPose(layer).transformDirection(SFVec3f{0, 1, 0});
}

Mat4 X3DExecutionContext::viewMatrix() const { return cameraPose().inverse(); }

Mat4 X3DExecutionContext::defaultViewerPose() { return Mat4::translation(SFVec3f{0, 0, 10}); }

void X3DExecutionContext::setViewpointOffset(X3DNode *vp, const ViewpointOffset &off) {
  state_->offsets_[vp] = off;
}

void X3DExecutionContext::clearViewerWorldPose() { state_->viewerWorldPose_.reset(); }

const HeadPose &X3DExecutionContext::headPose() const { return state_->head_; }

SFVec3f X3DExecutionContext::cameraWorldPosition() const {
  return cameraPose().transformPoint(SFVec3f{0, 0, 0});
}

SFVec3f X3DExecutionContext::cameraWorldUp() const {
  return cameraPose().transformDirection(SFVec3f{0, 1, 0});
}

extract::CameraDesc X3DExecutionContext::cameraOf(const X3DNode *layer, std::size_t index) const {
  extract::CameraDesc cam;
  cam.viewMatrix = viewMatrix(layer);
  if (const auto *projection = viewProjection(index); projection && layer == activeLayer())
    cam.projection = *projection;
  const auto *vp = boundViewpoint(layer);
  if (!vp) vp = defaultNavigationViewpoint(layer);
  applyViewpointProjection(cam, vp, boundNavigationInfo(layer));
  if (!vp && isUnboundLayoutLayer(layer)) {
    cam.ortho = true;
    cam.orthoFieldOfView = {-1, -1, 1, 1};
  }
  return cam;
}

namespace {

ViewpointGroupDesc describeViewpointGroup(X3DExecutionContext &ctx, const X3DNode &group,
                                          const Mat4 &world, const SFVec3f &eye) {
  ViewpointGroupDesc desc;
  desc.id = ctx.idOf(&group);
  desc.node = &group;
  desc.description = geombounds::getField<std::string>(group, "description", {});
  desc.displayed = geombounds::getField<bool>(group, "displayed", true);
  desc.retainUserOffsets = geombounds::getField<bool>(group, "retainUserOffsets", false);
  // §23.4.7 uses the ProximitySensor box in the group's placement frame,
  // with an explicit always-usable exception for an all-zero size.
  const SFVec3f size = geombounds::getField<SFVec3f>(group, "size", {0, 0, 0});
  if (size == SFVec3f{0, 0, 0}) return desc;
  desc.inRange = false;
  if (!(size.x > 0 && size.y > 0 && size.z > 0)) return desc;
  if (const auto inv = world.tryInverse()) {
    const SFVec3f local = inv->transformPoint(eye);
    const auto center = geombounds::getField<SFVec3f>(group, "center", {0, 0, 0});
    desc.inRange = std::fabs(local.x - center.x) <= size.x * 0.5f &&
                   std::fabs(local.y - center.y) <= size.y * 0.5f &&
                   std::fabs(local.z - center.z) <= size.z * 0.5f;
  }
  return desc;
}

enum class GroupEligibility { Outside, Hidden, Listed };

struct GroupPlacement {
  std::vector<ViewpointGroupDesc> groups;
  GroupEligibility eligibility;
  std::size_t documentOrder;
  bool inlined; ///< every placement is inside an Inline
};

using GroupChains = std::unordered_map<const X3DNode *, GroupPlacement>;

GroupChains groupChains(X3DExecutionContext &ctx, const X3DNode *layer,
                        const std::vector<std::weak_ptr<X3DNode>> &roots,
                        const ProtoPeersByPrimary &peers, const ViewpointPaths::NodeSet *paths,
                        const X3DNode *viewpoint = nullptr) {
  GroupChains out;
  std::unordered_set<const X3DNode *> activePeerPlacements;
  std::vector<ViewpointGroupDesc> groups;
  extract::PathKey path;
  WalkBudget budget(kMaxGraphWalkVisits);
  const auto eye = ctx.cameraWorldPosition(layer);
  const auto walk = [&](auto &self, const X3DNode *node, const Mat4 &parentWorld,
                        GroupEligibility parentEligibility, bool parentInLayout, bool inlined) -> void {
    if (!node || (paths && !paths->contains(node)) || !budget.spend() || path.size() + activePeerPlacements.size() >= kMaxNestingDepth ||
        std::find(path.begin(), path.end(), node) != path.end() ||
        activePeerPlacements.contains(node))
      return;
    auto eligibility = parentEligibility;
    if (dynamic_cast<const x3d::nodes::X3DViewpointNode *>(node) &&
        (!viewpoint || viewpoint == node)) {
      const auto found = out.find(node);
      if (found == out.end()) {
        out.emplace(node, GroupPlacement{groups, eligibility, out.size(), inlined});
      } else {
        found->second.inlined = found->second.inlined && inlined;
        if (found->second.eligibility < eligibility) {
          found->second.groups = groups;
          found->second.eligibility = eligibility;
        }
      }
    }

    path.push_back(node);
    const bool inLayout = parentInLayout || layout::isLayoutFrame(node);
    Mat4 world = parentWorld;
    if (inLayout) world = ctx.layoutPathFrame(path, node);
    else if (TransformSystem::isTransform(node))
      world = world * TransformSystem::localMatrix(node, ctx.geoProjection());

    const bool isGroup = node->nodeTypeName() == "ViewpointGroup";
    if (isGroup) {
      groups.push_back(describeViewpointGroup(ctx, *node, world, eye));
      const auto &desc = groups.back();
      const auto own = !desc.inRange ? GroupEligibility::Outside
                    : desc.displayed ? GroupEligibility::Listed : GroupEligibility::Hidden;
      eligibility = std::min(eligibility, own);
    }
    forEachSceneChild(ctx.inlineScenes(), *node, [&](const FieldInfo &f, const std::shared_ptr<X3DNode> &child) {
      if (f.x3dName != "metadata" && !reportsOnly(f))
        self(self, child.get(), world, eligibility, inLayout, inlined || ctx.inlineScenes().contains(node));
    });
    if (isGroup) groups.pop_back();
    path.pop_back();

    const auto placement = peers.find(node);
    if (placement != peers.end()) {
      activePeerPlacements.insert(node);
      for (const auto *peer : placement->second)
        self(self, peer, parentWorld, parentEligibility, parentInLayout, inlined);
      activePeerPlacements.erase(node);
    }
  };

  // Each layer has its own viewpoint list and its own viewer. Begin at the
  // explicit layer node or at the roots belonging to layer zero.
  if (layer) {
    if (const auto *set = ctx.layerIndex().layerSet()) path.push_back(set);
    walk(walk, layer, Mat4::identity(), GroupEligibility::Listed, false, false);
  } else {
    std::unordered_set<const X3DNode *> placed;
    for (const auto &[primary, secondaries] : peers)
      placed.insert(secondaries.begin(), secondaries.end());
    for (const auto &slot : roots)
      if (const auto root = slot.lock(); root && !layering::isLayerSet(root.get()) &&
          !placed.contains(root.get()))
        walk(walk, root.get(), Mat4::identity(), GroupEligibility::Listed, false, false);
  }
  return out;
}

} // namespace

const std::unordered_set<const X3DNode *> *X3DExecutionContext::viewpointPaths() {
  return state_->viewpointPaths_.nodes(sceneTopologyRevision_, sceneRoots_, orderedProtoPeers(),
                                       inlineScenes());
}

std::vector<ViewpointGroupDesc> X3DExecutionContext::viewpointGroupsOf(const X3DNode *vp) {
  if (!vp) return {};
  auto chains = groupChains(*this, layerOf(vp), sceneRoots_, orderedProtoPeers(), viewpointPaths(), vp);
  const auto it = chains.find(vp);
  return it == chains.end() ? std::vector<ViewpointGroupDesc>{} : std::move(it->second.groups);
}

bool X3DExecutionContext::viewpointRetainsOffsets(const X3DNode *vp) {
  if (!vp) return false;
  if (geombounds::getField<bool>(*vp, "retainUserOffsets", false)) return true;
  const auto groups = viewpointGroupsOf(vp);
  return std::any_of(groups.begin(), groups.end(), [](const ViewpointGroupDesc &group) {
    return group.retainUserOffsets;
  });
}

std::vector<ViewpointDesc> X3DExecutionContext::viewpoints(const X3DNode *layer) {
  std::vector<ViewpointDesc> out;
  auto viewpoints = state_->bindings_.enrolled("Viewpoint", layer);
  if (viewpoints.empty()) return out;
  const X3DNode *nav = boundNavigationInfo(layer);
  const X3DNode *bound = boundViewpoint(layer);
  const auto *paths = viewpointPaths();
  auto chains = groupChains(*this, layer, sceneRoots_, orderedProtoPeers(), paths);
  const auto worlds = pick_.worldsOf(viewpoints, paths);
  // The bind stack tracks enrollment. The optional list tracks scene order
  // (§23.2.5), including when an earlier Inline finishes loading later.
  const auto orderOf = [&](const X3DNode *vp) {
    const auto found = chains.find(vp);
    return found == chains.end() ? chains.size() : found->second.documentOrder;
  };
  std::stable_sort(viewpoints.begin(), viewpoints.end(), [&](const X3DNode *a, const X3DNode *b) {
    return orderOf(a) < orderOf(b);
  });
  for (X3DNode *vp : viewpoints) {
    const auto placement = chains.find(vp);
    if (sceneGraphBuilt_ && placement == chains.end()) continue;
    if (!browser().inlineViewpoints() && placement != chains.end() && placement->second.inlined) continue;
    ViewpointDesc d;
    d.id = idOf(vp);
    d.node = vp;
    d.description = geombounds::getField<std::string>(*vp, "description", {});
    const auto world = worlds.find(vp);
    d.worldPose = (world == worlds.end() ? Mat4::identity() : world->second) * viewpointLocalPose(*vp);
    d.camera.viewMatrix = d.worldPose.inverse();
    applyViewpointProjection(d.camera, vp, nav);
    d.bound = vp == bound;
    if (placement != chains.end()) {
      d.groups = std::move(placement->second.groups);
      d.usable = placement->second.eligibility != GroupEligibility::Outside;
      d.listed = placement->second.eligibility == GroupEligibility::Listed;
    }
    out.push_back(std::move(d));
  }
  return out;
}

bool X3DExecutionContext::hasLayer(int id) const {
  return id == 0 || layering::layerAt(layerIndex().layerSet(), id);
}

bool X3DExecutionContext::stepViewpoint(ViewpointStep step, std::optional<int> layerId) {
  const X3DNode *layer = activeLayer();
  if (layerId) {
    layer = layering::layerAt(layerIndex().layerSet(), *layerId);
    if (!hasLayer(*layerId)) return false;
  }
  const X3DNode *bound = boundViewpoint(layer), *from = bound;
  const auto &steps = state_->steps_;
  if (const auto last = steps.find(layer);
      last != steps.end() && last->second.tick == tickGeneration_ && last->second.bound == bound)
    if (const auto *selected = nodeById(last->second.to)) from = selected;

  auto usable = viewpoints(layer);
  std::erase_if(usable, [](const ViewpointDesc &vp) { return !vp.usable; });
  if (usable.empty()) return true;
  const auto at = static_cast<std::size_t>(
      std::ranges::find(usable, from, &ViewpointDesc::node) - usable.begin());
  const std::size_t n = usable.size();
  std::size_t to = 0;
  switch (step) {
  case ViewpointStep::First: break;
  case ViewpointStep::Last: to = n - 1; break;
  case ViewpointStep::Next: to = at + 1 < n ? at + 1 : 0; break;
  case ViewpointStep::Previous: to = at == 0 || at == n ? n - 1 : at - 1; break;
  }
  (void)postViewpointSelection(nodeById(usable[to].id));
  return true;
}

BrowserState &X3DExecutionContext::browser() { return state_->browser_; }
const BrowserState &X3DExecutionContext::browser() const { return state_->browser_; }

std::vector<ViewpointDesc> X3DExecutionContext::sceneViewpoints() {
  auto out = viewpoints(nullptr);
  const X3DNode *set = layerIndex().layerSet();
  if (!set) return out;
  // Layer zero's viewpoints under the roots that precede the LayerSet.
  std::vector<std::weak_ptr<X3DNode>> before;
  for (const auto &slot : sceneRoots_) {
    if (const auto root = slot.lock(); root.get() == set) break;
    before.push_back(slot);
  }
  const auto leading = groupChains(*this, nullptr, before, orderedProtoPeers(), viewpointPaths());
  const auto split = std::stable_partition(out.begin(), out.end(), [&](const ViewpointDesc &d) {
    return leading.contains(d.node);
  });
  std::vector<ViewpointDesc> trailing(std::make_move_iterator(split),
                                      std::make_move_iterator(out.end()));
  out.erase(split, out.end());
  for (const auto &layer : layering::read<layering::NodeList>(*set, "layers", {})) {
    if (!layer) continue;
    auto list = viewpoints(layer.get());
    std::move(list.begin(), list.end(), std::back_inserter(out));
  }
  std::move(trailing.begin(), trailing.end(), std::back_inserter(out));
  return out;
}

void X3DExecutionContext::applyViewpointProjection(extract::CameraDesc &cam, const X3DNode *vp,
                                                   const X3DNode *nav) {
  float nearD = -1.0f, farD = -1.0f;
  if (vp) {
    if (vp->nodeTypeName() == "OrthoViewpoint") {
      cam.ortho = true;
      cam.orthoFieldOfView = layering::read<std::vector<float>>(*vp, "fieldOfView", {});
    } else {
      cam.fieldOfView = layering::read<float>(*vp, "fieldOfView", 0.7854f);
    }
    nearD = layering::read<float>(*vp, "nearDistance", -1.0f);
    farD = layering::read<float>(*vp, "farDistance", -1.0f);
  }
  const auto usableDistance = [](float value) { return value > 0.0f && std::isfinite(value); };
  if (nav) {
    if (!usableDistance(nearD)) {
      const auto avatar = layering::read<std::vector<float>>(*nav, "avatarSize", {});
      if (!avatar.empty() && avatar.front() > 0.0f) nearD = 0.5f * avatar.front();
    }
    if (!usableDistance(farD)) farD = layering::read<float>(*nav, "visibilityLimit", 0.0f);
  }
  if (usableDistance(nearD)) cam.nearPlane = nearD;
  cam.farLimited = usableDistance(farD);
  if (cam.farLimited) {
    cam.farPlane = farD;
  } else if (cam.nearPlane >= cam.farPlane) {
    // With no scene limit the projection still needs a finite far plane.
    constexpr double maxDistance = std::numeric_limits<float>::max();
    cam.farPlane = static_cast<float>(std::min(2.0 * cam.nearPlane, maxDistance));
  }
  // Incompatible authored distances are diagnosed by validation. Keep the
  // effective camera usable for tolerant loading and later ROUTE writes.
  if (cam.nearPlane >= cam.farPlane) {
    cam.nearPlane = 0.5f * cam.farPlane;
    if (cam.nearPlane == 0.0f) {
      cam.nearPlane = cam.farPlane;
      cam.farPlane = std::nextafter(cam.farPlane, 1.0f);
    }
  }
}

Mat4 X3DExecutionContext::cameraPose(const X3DNode *layer) const {
  return layer == activeLayer() ? cameraPose() : viewerBasePose(layer);
}

Mat4 X3DExecutionContext::viewerBasePose(const X3DNode *layer) const {
  const X3DNode *vp = boundViewpoint(layer);
  return vp ? viewpointOffset(vp).worldEye(boundViewpointWorldPose(layer))
            : defaultNavigationPose(layer);
}

Mat4 X3DExecutionContext::cameraPose() const {
  if (state_->viewerWorldPose_) return *state_->viewerWorldPose_;
  return viewerBasePose() *
         (Mat4::translation(state_->head_.position) * Mat4::rotation(state_->head_.orientation));
}

Mat4 X3DExecutionContext::viewerBasePose() const {
  return viewerBasePose(activeLayer());
}

X3DNode *X3DExecutionContext::navigationViewpoint() { return navigationViewpoint(activeLayer()); }

X3DNode *X3DExecutionContext::navigationViewpoint(const X3DNode *layer) {
  if (auto *vp = boundViewpoint(layer)) return vp;
  if (const auto found = state_->defaultViewpoints_.find(layer); found != state_->defaultViewpoints_.end())
    return found->second.get();
  std::unique_ptr<X3DNode> implicit;
  if (isUnboundLayoutLayer(layer)) implicit = std::make_unique<nodes::OrthoViewpoint>();
  else implicit = std::make_unique<nodes::Viewpoint>();
  return state_->defaultViewpoints_.emplace(layer, std::move(implicit)).first->second.get();
}

const X3DNode *X3DExecutionContext::defaultNavigationViewpoint(const X3DNode *layer) const {
  const auto found = state_->defaultViewpoints_.find(layer);
  return found == state_->defaultViewpoints_.end() ? nullptr : found->second.get();
}

Mat4 X3DExecutionContext::defaultNavigationPose(const X3DNode *layer) const {
  const auto *vp = defaultNavigationViewpoint(layer);
  return vp ? viewpointOffset(vp).worldEye(viewpointLocalPose(*vp)) : defaultViewerPose();
}

const ViewpointOffset & X3DExecutionContext::viewpointOffset(const X3DNode *vp) const {
  static const ViewpointOffset kIdentity{};
  auto it = state_->offsets_.find(vp);
  return it == state_->offsets_.end() ? kIdentity : it->second;
}

bool X3DExecutionContext::setViewerWorldPose(const Mat4 &pose) {
  auto rigid = rigidViewerPose(pose);
  if (!rigid) return false;
  state_->viewerWorldPose_ = *rigid;
  return true;
}

bool X3DExecutionContext::setViewVolumes(std::span<const Mat4> worldToClip,
                                         std::span<const ViewEye> eyes, ClipDepth depth,
                                         std::span<const ViewPixels> pixels) {
  if (worldToClip.size() > ViewDependentSystem::kMaxViewVolumes ||
      (!eyes.empty() && eyes.size() != worldToClip.size()) ||
      (!pixels.empty() && pixels.size() != worldToClip.size())) return false;
  for (auto p : pixels)
    if (p.width <= 0 || p.height <= 0) return false;
  std::array<ViewVolume, ViewDependentSystem::kMaxViewVolumes> views;
  for (std::size_t i = 0; i < worldToClip.size(); ++i) {
    views[i].worldToClip = worldToClip[i];
    views[i].depth = depth;
    if (!eyes.empty()) views[i].eye = eyes[i];
    if (!pixels.empty()) views[i].pixels = pixels[i];
  }
  return setViews(std::span{views}.first(worldToClip.size()));
}

bool X3DExecutionContext::setViews(std::span<const ViewVolume> views) {
  auto *system = findSystem<ViewDependentSystem>();
  if (!system || views.size() > ViewDependentSystem::kMaxViewVolumes || !state_->hostViews_.set(views))
    return false;
  system->setViews(views);
  return true;
}

const ViewEye *X3DExecutionContext::drawViewEye(std::size_t index) const {
  return state_->hostViews_.drawEye(index);
}

const ViewEye *X3DExecutionContext::viewEye(std::size_t index) const {
  return state_->hostViews_.eye(index);
}

std::size_t X3DExecutionContext::viewCount() const { return state_->hostViews_.size(); }

const extract::HostProjection *X3DExecutionContext::viewProjection(std::size_t index) const {
  return state_->hostViews_.projection(index);
}

std::optional<Mat4> X3DExecutionContext::rigidViewerPose(const Mat4 &pose) {
  for (float v : pose.m)
    if (!std::isfinite(v)) return std::nullopt;
  const float tol = kViewerPoseTolerance;
  if (std::fabs(pose.m[3]) > tol || std::fabs(pose.m[7]) > tol ||
      std::fabs(pose.m[11]) > tol || std::fabs(pose.m[15] - 1.0f) > tol)
    return std::nullopt;
  using V = std::array<double, 3>;
  auto col = [&](int c) { return V{pose.m[c * 4], pose.m[c * 4 + 1], pose.m[c * 4 + 2]}; };
  auto dot = [](const V &a, const V &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; };
  const V x = col(0), y = col(1), z = col(2);
  for (const V &c : {x, y, z})
    if (std::fabs(dot(c, c) - 1.0) > 2.0 * tol) return std::nullopt;
  if (std::fabs(dot(x, y)) > tol || std::fabs(dot(y, z)) > tol ||
      std::fabs(dot(x, z)) > tol)
    return std::nullopt;
  const V cr{x[1] * y[2] - x[2] * y[1], x[2] * y[0] - x[0] * y[2],
             x[0] * y[1] - x[1] * y[0]};
  if (dot(cr, z) <= 0.0) return std::nullopt; // reflection
  // Gram-Schmidt: keep x's direction, then y's plane; z completes the frame.
  auto norm = [&](V v) {
    const double l = std::sqrt(dot(v, v));
    return V{v[0] / l, v[1] / l, v[2] / l};
  };
  const V nx = norm(x);
  const double d = dot(nx, y);
  const V ny = norm(V{y[0] - d * nx[0], y[1] - d * nx[1], y[2] - d * nx[2]});
  const V nz{nx[1] * ny[2] - nx[2] * ny[1], nx[2] * ny[0] - nx[0] * ny[2],
             nx[0] * ny[1] - nx[1] * ny[0]};
  Mat4 out = pose;
  for (int r = 0; r < 3; ++r) {
    out.m[r] = static_cast<float>(nx[r]);
    out.m[4 + r] = static_cast<float>(ny[r]);
    out.m[8 + r] = static_cast<float>(nz[r]);
  }
  out.m[3] = out.m[7] = out.m[11] = 0.0f;
  out.m[15] = 1.0f;
  return out;
}

} // namespace x3d::runtime
