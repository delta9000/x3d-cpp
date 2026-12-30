#include "DrawnRegion.hpp"

#include "Layering.hpp"
#include "NodeKind.hpp"
#include "Vec3.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace x3d::runtime {

namespace {

using extract::ViewportFractions;

ViewportFractions fractionsOf(const nodes::X3DNode &viewport) {
  return ViewportFractions::fromClipBoundary(
      layout::detail::read<std::vector<float>>(viewport, "clipBoundary", {0, 1, 0, 1}));
}

bool isLayoutLayer(const nodes::X3DNode &n) { return n.nodeTypeName() == "LayoutLayer"; }

// A row of a world-to-clip matrix.
struct Row {
  std::array<double, 4> v{};
  double point(const SFVec3f &p) const { return v[0] * p.x + v[1] * p.y + v[2] * p.z + v[3]; }
  double direction(const SFVec3f &d) const { return v[0] * d.x + v[1] * d.y + v[2] * d.z; }
  double length() const { return std::hypot(v[0], v[1], v[2]); }
};

struct ClipRows {
  Row x, y, w;
};

Row rowOf(const Mat4 &m, int row, double scale = 1) {
  Row r;
  for (int c = 0; c < 4; ++c) r.v[static_cast<std::size_t>(c)] = m.m[static_cast<std::size_t>(4 * c + row)] * scale;
  return r;
}

std::optional<ClipRows> clipRows(const extract::CameraDesc &camera, double aspect) {
  if (camera.projection) {
    const auto clip = camera.projection->inverseClip.tryInverse();
    if (!clip) return std::nullopt;
    return ClipRows{rowOf(*clip, 0), rowOf(*clip, 1), rowOf(*clip, 3)};
  }
  if (camera.ortho) {
    const auto e = extract::orthoExtents(camera, aspect);
    ClipRows rows{rowOf(camera.viewMatrix, 0, 1 / e.halfWidth), rowOf(camera.viewMatrix, 1, 1 / e.halfHeight), {}};
    rows.x.v[3] -= e.centerX / e.halfWidth;
    rows.y.v[3] -= e.centerY / e.halfHeight;
    rows.w.v[3] = 1;
    return rows;
  }
  const double half = std::tan(0.5 * camera.fieldOfView);
  const double halfX = aspect >= 1 ? half * aspect : half, halfY = aspect >= 1 ? half : half / aspect;
  if (!(half > 0)) return std::nullopt;
  return ClipRows{rowOf(camera.viewMatrix, 0, 1 / halfX), rowOf(camera.viewMatrix, 1, 1 / halfY),
                  rowOf(camera.viewMatrix, 2, -1)};
}

// The position in [-1, 1] that every point of the ray is drawn at.
std::optional<std::array<double, 2>> positionOf(const ClipRows &rows, const Ray &ray, double nearPlane) {
  const double length = vec3::length(ray.direction);
  const double wo = rows.w.point(ray.origin), wd = rows.w.direction(ray.direction);
  std::array<double, 2> at{};
  const std::array<const Row *, 2> axes{&rows.x, &rows.y};
  // Clip w grows along a perspective ray and is the same everywhere in a parallel view.
  const bool parallel = std::abs(wd) <= 1e-7 * length * std::max(rows.x.length(), rows.y.length());
  for (std::size_t i = 0; i < 2; ++i) {
    const double o = axes[i]->point(ray.origin), d = axes[i]->direction(ray.direction);
    const double scale = axes[i]->length();
    if (parallel) {
      if (!(wo > 0) || !(std::abs(d) <= 1e-4 * length * scale)) return std::nullopt;
      at[i] = o / wo;
    } else {
      if (!(wd > 0)) return std::nullopt;
      at[i] = d / wd;
      // How far the ray passes beside the eye.
      const double slack = 1e-3 * std::max(nearPlane, 0.0) + 4e-6 * vec3::length(ray.origin);
      if (!(std::abs(o - at[i] * wo) <= slack * scale)) return std::nullopt;
    }
    if (!std::isfinite(at[i])) return std::nullopt;
  }
  return at;
}

// Undo the rounding on the way through a world ray: hosts give whole or half pixels.
double pixelAt(double p) {
  const double near = std::round(2 * p) / 2;
  return std::abs(p - near) < 0.01 ? near : p;
}

} // namespace

bool DrawnRegion::changedBy(const nodes::X3DNode &n) {
  return hasNodeKind(&n, kKindLayoutFrameSource) &&
         (layout::detail::isViewport(&n) || isLayoutLayer(n) ||
          layout::detail::isViewport(layout::detail::node(n, "viewport").get()));
}

// As SceneExtractor gives an item its regions.
void DrawnRegion::enter(const nodes::X3DNode &n, bool isLayer, int surfaceWidth, int surfaceHeight) {
  if (hasNodeKind(&n, kKindLayoutFrameSource)) {
    if (layout::detail::isViewport(&n)) viewport = viewport.nested(fractionsOf(n));
    if (const auto own = layout::detail::node(n, "viewport"); layout::detail::isViewport(own.get()))
      viewport = viewport.nested(fractionsOf(*own));
    if (isLayoutLayer(n)) {
      clip = {};
      if (const auto layout = layout::layoutOf(n)) {
        const auto region = extract::viewportRegion(viewport, surfaceWidth, surfaceHeight);
        const auto rect = layout::outermostRectangle(layout::LayoutParams::of(*layout),
                                                     static_cast<float>(region.width),
                                                     static_cast<float>(region.height));
        const auto unit = [](float v) { return std::clamp(v, 0.0f, 1.0f); };
        clip = viewport.nested({unit(rect.left), unit(rect.right), unit(rect.bottom), unit(rect.top)});
      }
    }
  }
  if (isLayer) layer = viewport;
}

DrawnRegion DrawnRegion::ofLayer(const nodes::X3DNode *layer, int surfaceWidth, int surfaceHeight) {
  DrawnRegion region;
  if (layer) region.enter(*layer, true, surfaceWidth, surfaceHeight);
  return region;
}

DrawnRegion DrawnRegion::of(const extract::PathKey &path, int surfaceWidth, int surfaceHeight) {
  DrawnRegion region;
  const auto *layer = layering::layerOfPath(path);
  for (std::size_t i = 0; i + 1 < path.size(); ++i)
    region.enter(*path[i], i == 1 && path[i] == layer, surfaceWidth, surfaceHeight);
  return region;
}

std::optional<PointerSight> PointerSight::of(const extract::Picture &picture, const ViewportFractions &layer,
                                             const Ray &ray) {
  const auto region = extract::viewportRegion(layer, picture.width, picture.height);
  if (region.empty()) return std::nullopt;
  const auto rows = clipRows(picture.camera, region.aspect);
  if (!rows) return std::nullopt;
  const auto at = positionOf(*rows, ray, picture.camera.nearPlane);
  if (!at) return std::nullopt;
  PointerSight sight;
  sight.picture_ = picture;
  sight.ray_ = ray;
  sight.x_ = pixelAt(region.x + ((*at)[0] + 1) / 2 * region.width);
  sight.y_ = pixelAt(region.y + ((*at)[1] + 1) / 2 * region.height);
  const auto &w = rows->w.v;
  sight.depth_ = SFVec3f{static_cast<float>(w[0]), static_cast<float>(w[1]), static_cast<float>(w[2])};
  if (!(rows->w.direction(ray.direction) > 0)) sight.depth_ = ray.direction; // a parallel view
  if (picture.camera.ortho && !picture.camera.projection) sight.depth_ = ray.direction;
  return sight;
}

// The top row of pixels is inside and the one below the bottom is not, as for a layer.
bool PointerSight::inside(const extract::ViewportRegion &r) const {
  return !r.empty() && x_ >= r.x && x_ < r.x + r.width && y_ > r.y && y_ <= r.y + r.height;
}

bool PointerSight::within(const extract::ViewportFractions &viewport) const {
  return inside(extract::viewportRegion(viewport, picture_.width, picture_.height));
}

bool PointerSight::shows(const DrawnRegion &region) const {
  return within(region.viewport) &&
         (region.clip.full() || inside(extract::clipRegion(region.clip, picture_.width, picture_.height)));
}

std::optional<Ray> PointerSight::through(const DrawnRegion &region) const {
  if (region.viewport == region.layer) return ray_;
  const auto r = extract::viewportRegion(region.viewport, picture_.width, picture_.height);
  if (r.empty()) return std::nullopt;
  Ray out;
  if (const auto &projection = picture_.camera.projection) {
    const auto ray = projection->ray(static_cast<float>((x_ - r.x) / r.width * 2 - 1),
                                     static_cast<float>((y_ - r.y) / r.height * 2 - 1));
    if (!ray) return std::nullopt;
    out = *ray;
  } else {
    out = extract::cameraRay(picture_.camera, r, static_cast<float>(x_), static_cast<float>(y_));
  }
  const float ahead = vec3::dot(vec3::sub(ray_.origin, out.origin), depth_) / vec3::dot(out.direction, depth_);
  if (!std::isfinite(ahead)) return std::nullopt;
  out.origin = out.pointAt(ahead);
  return out;
}

float PointerSight::perDistance(const Ray &through) const {
  const float own = vec3::dot(ray_.direction, depth_) * vec3::length(through.direction);
  const float ratio = vec3::dot(through.direction, depth_) * vec3::length(ray_.direction) / own;
  return std::isfinite(ratio) && ratio > 0 ? ratio : 1;
}

} // namespace x3d::runtime
