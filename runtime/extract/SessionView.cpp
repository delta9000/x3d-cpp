#include "SessionView.hpp"

#include "CameraFit.hpp"
#include "DrawnRegion.hpp"
#include "GeometryFields.hpp"
#include "Layering.hpp"
#include "NodeKind.hpp"
#include "PointingSensorSystem.hpp"
#include "RuntimeSession.hpp"
#include "SceneEdge.hpp"
#include "VisiblePlacements.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/X3DSensorNode.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <memory>
#include <stdexcept>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace x3d::runtime {
namespace {

// The direction that cpu_raster frames a scene from.
constexpr SFVec3f kFitDirection{0.45f, 0.35f, 1.0f};
constexpr float kFitMargin = 1.25f;

// Aiming at a node: placements looked at, and picks spent on them.
constexpr std::size_t kMaxAimPlacements = 512;
constexpr std::size_t kMaxAimPicks = 6000, kMinAimPicks = 16;
/// Picks times visible placements: a pick in a large scene costs more.
constexpr std::size_t kAimWork = 1'500'000;

struct LayerView {
  const X3DNode *node = nullptr;
  bool active = false, pickable = true;
  extract::ViewportRegion region;
  extract::CameraDesc camera;
  std::shared_ptr<const extract::Picture> picture;
};

// The rendered layers, bottom first, as SceneExtractor::layers() lists them.
// That call also advances the cameraChanged flag a drawing host reads.
std::vector<LayerView> layerViews(RuntimeSession &session, const SessionView &view, int width,
                                  int height) {
  auto &ctx = session.context();
  const X3DNode *set = ctx.layerIndex().layerSet(), *active = ctx.activeLayer();
  std::vector<LayerView> out;
  const auto add = [&](const X3DNode *layer) {
    LayerView v;
    v.node = layer;
    v.active = layer == active;
    v.pickable = layering::pickable(layer);
    v.region = extract::viewportRegion(extract::SceneExtractor::viewportOf(layer), width, height);
    v.camera = v.active ? view.camera : ctx.cameraOf(layer);
    if (v.region.empty()) return;
    v.picture = std::make_shared<extract::Picture>(extract::Picture{v.camera, width, height});
    out.push_back(std::move(v));
  };
  if (!set) {
    add(nullptr);
    return out;
  }
  for (const int ordinal : layering::read<std::vector<int>>(*set, "order", {0})) {
    const X3DNode *layer = layering::layerAt(set, ordinal);
    if ((ordinal == 0 || layer) && layering::rendered(set, layer)) add(layer);
  }
  return out;
}

PointerBearing bearingAt(const std::vector<LayerView> &layers, float x, float y, int width,
                         int height) {
  PointerBearing out;
  out.x = x;
  out.y = y;
  const float px = x * static_cast<float>(width), py = (1 - y) * static_cast<float>(height);
  out.screenX = x;
  out.screenY = 1 - y;
  for (const auto &layer : layers) {
    const auto &r = layer.region;
    const bool inside = px >= static_cast<float>(r.x) && px < static_cast<float>(r.x + r.width) &&
                        py > static_cast<float>(r.y) && py <= static_cast<float>(r.y + r.height);
    auto bearing = extract::pointerRay(layer.camera, r, px, py);
    if (!bearing) continue;
    // Without a far limit of the scene, a picture's far plane moves out to its content.
    if (!layer.camera.farLimited && !layer.camera.projection)
      bearing->range = std::numeric_limits<float>::infinity();
    out.present |= inside;
    if (layer.active) {
      out.ray = bearing->ray;
      out.screenX = (px - static_cast<float>(r.x)) / static_cast<float>(r.width);
      out.screenY = (py - static_cast<float>(r.y)) / static_cast<float>(r.height);
    }
    out.rays.push_back({layer.node, bearing->ray, inside && layer.pickable ? bearing->range : 0, layer.picture});
  }
  return out;
}

// The part of `box` in `region`, if any.
std::optional<extract::ScreenBox> cutTo(extract::ScreenBox box, const extract::ViewportRegion &region) {
  box.left = std::max(box.left, static_cast<float>(region.x));
  box.right = std::min(box.right, static_cast<float>(region.x + region.width));
  box.bottom = std::max(box.bottom, static_cast<float>(region.y));
  box.top = std::min(box.top, static_cast<float>(region.y + region.height));
  if (!(box.left < box.right) || !(box.bottom < box.top)) return std::nullopt;
  return box;
}

void meet(const RuntimeSession &session, PointerAim &aim) {
  const auto &ctx = session.context();
  aim.pick = {};
  aim.targets = {};
  for (auto it = aim.bearing.rays.rbegin(); it != aim.bearing.rays.rend() && !aim.pick.hit; ++it)
    aim.pick = ctx.pickPointerLayer(*it);
  if (!aim.pick.hit) return;
  aim.targets = session.interactionTargets(aim.pick);
  if (!aim.targets.sensors.empty() &&
      PointingSensorSystem::tiedAnchor(ctx, aim.pick) != aim.targets.anchor)
    aim.targets.anchor = nullptr;
}

bool isPointingSensor(const X3DNode &node) {
  const auto &type = node.nodeTypeName();
  return hasNodeKind(&node, kKindTouchSensor) || type == "PlaneSensor" ||
         type == "SphereSensor" || type == "CylinderSensor";
}

/// The lowest node on the path with a DEF name that is not one of `around`, else the one that was hit.
const X3DNode *nearestNamed(const extract::PathKey &path, const std::unordered_set<const X3DNode *> &around) {
  for (auto it = path.rbegin(); it != path.rend(); ++it)
    if (!(*it)->getDEF().empty() && !around.contains(*it)) return *it;
  return path.empty() ? nullptr : path.back();
}

/// Which visible geometry a press on the node may land on.
class Target {
public:
  Target(const RuntimeSession &session, const X3DNode &node)
      : ctx_(session.context()), node_(node), sensor_(isPointingSensor(node)) {
    if (sensor_)
      for (const X3DNode *root : ctx_.sceneRoots()) atRoot_ |= root == &node_;
  }

  bool sensor() const { return sensor_; }

  bool covers(const extract::PathKey &path) {
    if (path.empty()) return false;
    if (!sensor_)
      return std::find(path.begin(), path.end(), &node_) != path.end() ||
             geombounds::sfGeometry(*path.back()).get() == &node_;
    if (atRoot_ && !layering::isLayerSet(path.front())) return true;
    // A sensor senses what is below its parent, and never its parent itself.
    return std::any_of(path.begin(), path.end() - 1, [&](const X3DNode *n) { return holds(n); });
  }

  bool taken(const PointerAim &aim) {
    if (sensor_)
      return std::find(aim.targets.sensors.begin(), aim.targets.sensors.end(), &node_) !=
             aim.targets.sensors.end();
    if (hasNodeKind(&node_, kKindAnchor)) return aim.targets.anchor == &node_;
    return covers(aim.pick.path) || aim.pick.geometry == &node_ || aim.pick.node == &node_;
  }

private:
  bool holds(const X3DNode *group) {
    const auto [found, added] = holds_.try_emplace(group, false);
    if (added)
      forEachSceneChild(ctx_.inlineScenes(), *group,
                        [this, &held = found->second](const FieldInfo &,
                                                      const std::shared_ptr<X3DNode> &child) {
                          if (child.get() == &node_) held = true;
                        });
    return found->second;
  }

  const X3DExecutionContext &ctx_;
  const X3DNode &node_;
  bool sensor_, atRoot_ = false;
  std::unordered_map<const X3DNode *, bool> holds_;
};

} // namespace

SessionView sessionView(RuntimeSession &session, const ViewRequest &request) {
  auto &ctx = session.context();
  if ((request.viewpoint != nullptr) + (request.frame != nullptr) + request.eye.has_value() + request.whole > 1)
    throw std::invalid_argument("a view takes one of a Viewpoint, a node to frame, an eye and the whole scene");
  SessionView view;
  const X3DNode *layer = ctx.activeLayer();
  if (request.viewpoint) {
    for (auto &vp : ctx.viewpoints(layer))
      if (vp.node == request.viewpoint) {
        view.camera = std::move(vp.camera);
        view.viewpoint = vp.node;
        return view;
      }
    throw std::invalid_argument("not a Viewpoint of the layer that navigation moves in");
  }
  view.camera = ctx.cameraOf(layer);
  view.viewpoint = ctx.boundViewpoint(layer);
  // The scene's own clip distances and angle, when its camera is replaced.
  const auto lens = [&] {
    if (view.camera.ortho) view.camera.ortho = false, view.camera.orthoFieldOfView.clear();
    view.camera.projection.reset();
    view.viewpoint = nullptr;
  };
  const auto fit = [&](const Aabb &bounds) {
    lens();
    const auto fitted =
        extract::fitCamera(bounds, view.camera.fieldOfView, kFitDirection, kFitMargin);
    view.camera.viewMatrix = fitted.viewMatrix;
    if (!ctx.boundNavigationInfo(layer)) {
      view.camera.nearPlane = fitted.nearPlane;
      view.camera.farPlane = fitted.farPlane;
      view.camera.farLimited = false;
    }
  };
  if (request.frame || request.whole) {
    Aabb bounds;
    bool elsewhere = false;
    std::optional<Target> target;
    if (request.frame) target.emplace(session, *request.frame);
    visitGeometryBounds(ctx, session.scene(), [&](const extract::PathKey &path, const X3DNode *in,
                                                  const Aabb &box) {
      if (target && !target->covers(path)) return true;
      if (in == layer) bounds.unionWith(box);
      else elsewhere = true;
      return true;
    });
    if (bounds.empty)
      throw std::invalid_argument(
          elsewhere ? "nothing to frame: the geometry is in another layer than the one that navigation moves in"
          : target  ? "nothing to frame: the node shows no geometry"
                    : "nothing to frame: the scene shows no geometry");
    fit(bounds);
  } else if (request.eye) {
    const auto &[from, to] = *request.eye;
    for (const float v : {from.x, from.y, from.z, to.x, to.y, to.z})
      if (!std::isfinite(v)) throw std::invalid_argument("the eye and its target must be finite");
    const auto forward = vec3::sub(to, from);
    const float distance = vec3::length(forward);
    if (!std::isfinite(distance)) throw std::invalid_argument("the eye and its target are too far apart");
    if (!(distance > 0))
      throw std::invalid_argument("the eye and its target must be different points");
    lens();
    const bool steep = std::abs(forward.y) > 0.999f * distance;
    view.camera.viewMatrix =
        extract::lookAt(from, to, steep ? SFVec3f{0, 0, forward.y > 0 ? 1.0f : -1.0f} : SFVec3f{0, 1, 0});
  }
  return view;
}

const X3DNode *findViewpoint(RuntimeSession &session, std::string_view name) {
  const auto list = session.context().viewpoints();
  for (const auto &vp : list)
    if (vp.node->getDEF() == name) return vp.node;
  for (const auto &vp : list)
    if (!vp.description.empty() && vp.description == name) return vp.node;
  std::size_t number = 0;
  const auto [end, error] = std::from_chars(name.data(), name.data() + name.size(), number);
  if (error == std::errc{} && end == name.data() + name.size() && number >= 1 && number <= list.size())
    return list[number - 1].node;
  std::string text = "no Viewpoint '" + std::string(name) + "'";
  if (list.empty()) throw std::invalid_argument(text + "; the scene has none");
  text += "; the scene has";
  constexpr std::size_t kNamed = 12;
  for (std::size_t i = 0; i < std::min(list.size(), kNamed); ++i) {
    text += (i ? ", " : " ") + std::to_string(i + 1);
    if (const auto &def = list[i].node->getDEF(); !def.empty()) text += " " + def;
    if (!list[i].description.empty()) text += " '" + list[i].description + "'";
  }
  if (list.size() > kNamed) text += " and " + std::to_string(list.size() - kNamed) + " more";
  throw std::invalid_argument(text);
}

PointerBearing pointerAt(RuntimeSession &session, const SessionView &view, float x, float y,
                         int width, int height) {
  return bearingAt(layerViews(session, view, width, height), x, y, width, height);
}

void setPointer(PointerState &state, const PointerBearing &bearing) {
  state.setScreen(bearing.screenX, bearing.screenY);
  state.setRay(bearing.ray);
  state.setPresent(bearing.present);
  state.setLayerRays(bearing.rays);
}

void setPointer(X3DExecutionContext &ctx, const PointerBearing &bearing) {
  ctx.setPointerScreen(bearing.screenX, bearing.screenY);
  ctx.setPointer(bearing.ray);
  ctx.setPointerPresent(bearing.present);
  ctx.setPointerLayerRays(bearing.rays);
}

PointerAim aimAtPoint(RuntimeSession &session, const SessionView &view, float x, float y,
                      int width, int height) {
  PointerAim aim;
  aim.bearing = pointerAt(session, view, x, y, width, height);
  meet(session, aim);
  return aim;
}

PointerAim aimAtNode(RuntimeSession &session, const SessionView &view, const X3DNode *node,
                     int width, int height) {
  PointerAim failed;
  if (!node) {
    failed.problem = PointerAim::Problem::NotShown;
    return failed;
  }
  Target target(session, *node);
  if (target.sensor())
    if (const auto *sensor = dynamic_cast<const x3d::nodes::X3DSensorNode *>(node);
        sensor && !sensor->getEnabled()) {
      failed.problem = PointerAim::Problem::Disabled;
      return failed;
    }

  const auto layers = layerViews(session, view, width, height);
  std::vector<extract::ScreenBox> boxes; // every `stride`th one
  std::size_t stride = 1, inView = 0;
  std::unordered_set<const X3DNode *> around; // the way down to the target, and the target
  std::size_t placements = 0;
  bool shown = false, unpickable = false;
  visitGeometryBounds(session.context(), session.scene(),
                      [&](const extract::PathKey &path, const X3DNode *layer, const Aabb &box) {
                        ++placements;
                        if (!target.covers(path)) return true;
                        shown = true;
                        around.insert(path.begin(), path.end());
                        for (const auto &v : layers) {
                          if (v.node != layer) continue;
                          const auto drawn = DrawnRegion::of(path, width, height);
                          auto part = extract::viewportRegion(drawn.viewport, width, height);
                          if (part.empty()) continue;
                          auto at = extract::screenBox(box, v.camera, part);
                          if (at && !drawn.clip.full()) at = cutTo(*at, extract::clipRegion(drawn.clip, width, height));
                          if (at && !v.pickable) unpickable = true;
                          if (!at || !v.pickable || inView++ % stride) continue;
                          if (boxes.size() == kMaxAimPlacements) {
                            // Keep every other one, so that those kept stay spread over all.
                            for (std::size_t i = 0; i < boxes.size() / 2; ++i) boxes[i] = boxes[2 * i];
                            boxes.resize(boxes.size() / 2);
                            stride *= 2;
                          }
                          boxes.push_back(*at);
                        }
                        return true;
                      });
  if (boxes.empty()) {
    failed.problem = unpickable ? PointerAim::Problem::NotPickable
                     : shown    ? PointerAim::Problem::OutOfView
                                : PointerAim::Problem::NotShown;
    return failed;
  }

  // The middle of each piece of geometry first, then ever finer grids over it.
  const std::size_t maxPicks = std::clamp(kAimWork / placements, kMinAimPicks, kMaxAimPicks);
  const std::size_t skip = (boxes.size() + maxPicks - 1) / maxPicks;
  std::size_t picks = 0;
  int finished = 0; // the finest grid that was tried whole
  const X3DNode *covering = nullptr, *otherSensor = nullptr;
  for (const int side : {1, 3, 7, 17, 41}) {
    for (int i = 0; i < side * side && picks < maxPicks; ++i)
      for (std::size_t b = 0; b < boxes.size() && picks < maxPicks; b += skip) {
        ++picks;
        const auto &box = boxes[b];
        // Outward from the middle row and column.
        const auto outward = [side](int k) { return side / 2 + (k % 2 ? (k + 1) / 2 : -(k / 2)); };
        const auto at = [side](float low, float high, int k) {
          return low + (high - low) * (static_cast<float>(k) + 0.5f) / static_cast<float>(side);
        };
        const float px = at(box.left, box.right, outward(i % side));
        const float py = at(box.bottom, box.top, outward(i / side));
        PointerAim aim;
        aim.bearing = bearingAt(layers, px / static_cast<float>(width),
                                1 - py / static_cast<float>(height), width, height);
        meet(session, aim);
        if (!aim.pick.hit) continue;
        if (target.taken(aim)) return aim;
        if (target.covers(aim.pick.path)) {
          if (!otherSensor)
            otherSensor = !aim.targets.sensors.empty() ? aim.targets.sensors.front()
                                                       : aim.targets.anchor;
        } else if (!covering) {
          covering = nearestNamed(aim.pick.path, around);
        }
      }
    if (picks == maxPicks) break;
    finished = side;
  }
  // A look at a part of the geometry does not show that all of it is covered.
  const bool thorough = finished >= 7 && stride == 1 && skip == 1;
  failed.problem = !thorough     ? PointerAim::Problem::Missed
                   : otherSensor ? PointerAim::Problem::OtherSensor
                   : covering    ? PointerAim::Problem::Covered
                                 : PointerAim::Problem::Missed;
  failed.blocker = otherSensor ? otherSensor : covering;
  return failed;
}

std::string describeProblem(const PointerAim &aim, const std::string &target,
                            const std::function<std::string(const X3DNode *)> &nameOf) {
  using Problem = PointerAim::Problem;
  switch (aim.problem) {
  case Problem::None: return {};
  case Problem::Disabled: return target + " is disabled: its enabled field is FALSE";
  case Problem::NotShown: return target + " shows no geometry that a pointer can press";
  case Problem::OutOfView: return target + " is outside this view";
  case Problem::NotPickable: return target + " is in a Layer whose pickable field is FALSE";
  case Problem::Covered: return target + " is covered by " + nameOf(aim.blocker) + " in this view";
  case Problem::OtherSensor:
    return nameOf(aim.blocker) + ", nearer the geometry, takes a press on " + target;
  case Problem::Missed:
    return target + " is in view, but no position that was tried presses it" +
           (aim.blocker ? " (" + nameOf(aim.blocker) + " is in the way of some)" : "") +
           "; press a picture position instead";
  }
  return {};
}

} // namespace x3d::runtime
