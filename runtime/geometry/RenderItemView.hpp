// Camera projection and viewport mapping for layout, picking and rendering.
#ifndef X3D_RUNTIME_EXTRACT_RENDERITEMVIEW_HPP
#define X3D_RUNTIME_EXTRACT_RENDERITEMVIEW_HPP

#include "Mat4.hpp"
#include "Ray.hpp"

#include <array>
#include <vector>
#include <optional>

namespace x3d::runtime::extract {

// ViewportFractions — a render-surface sub-region in fractions of the full
// surface, lower-left origin (§35.4.3 Viewport.clipBoundary order: left, right,
// bottom, top). Nested viewports compose: an inner clipBoundary is a fraction of
// its enclosing region (a Layer.viewport, a Viewport grouping node, a
// LayoutGroup.viewport). Components are clamped to [0,1]; a reversed pair
// (left > right or bottom > top) is a zero-area region that shows nothing.
struct ViewportFractions {
  float left = 0.0f, right = 1.0f, bottom = 0.0f, top = 1.0f;

  bool full() const { return left <= 0.0f && right >= 1.0f && bottom <= 0.0f && top >= 1.0f; }
  bool empty() const { return !(right > left) || !(top > bottom); }

  // The region `inner` (fractions of this region) occupies, as surface fractions.
  ViewportFractions nested(const ViewportFractions &inner) const;

  // From an authored clipBoundary MFFloat (missing entries take the defaults).
  static ViewportFractions fromClipBoundary(const std::vector<float> &cb);

  bool operator==(const ViewportFractions &) const = default;
};

// ViewportRegion — ADR-0035's renderer contract: the pixel rectangle a layer or
// clipped subtree renders into (lower-left origin, like glViewport), and the
// aspect ratio its viewpoint projection uses. Remap semantics: the renderer sets
// its device viewport to {x, y, width, height}, scissors to the same rectangle,
// and builds the projection with `aspect` (the sub-rectangle's, not the
// surface's). A zero-area region draws nothing.
struct ViewportRegion {
  int x = 0, y = 0, width = 0, height = 0;
  float aspect = 1.0f;

  bool empty() const { return width <= 0 || height <= 0; }
  bool operator==(const ViewportRegion &) const = default;
};

// Map surface fractions onto a surfaceWidth x surfaceHeight pixel surface:
// x = l*W, y = b*H, w = (r-l)*W, h = (t-b)*H (edges floored, as glViewport
// consumers expect integer pixels).
ViewportRegion viewportRegion(const ViewportFractions &f, int surfaceWidth,
                              int surfaceHeight);

// Map clip fractions (RenderItem::clip) onto a surfaceWidth x surfaceHeight
// pixel surface: each edge rounds to the nearest pixel boundary, so a pixel is
// inside when its centre is (lower-left origin, like viewportRegion()).
ViewportRegion clipRegion(const ViewportFractions &f, int surfaceWidth,
                          int surfaceHeight);

// The pixels both regions cover; empty when they do not overlap.
ViewportRegion intersect(const ViewportRegion &a, const ViewportRegion &b);

struct HostProjection {
  Mat4 inverseClip;
  ClipDepth depth;
  int width, height;
  bool operator==(const HostProjection &) const = default;
  // Lower-left normalized device coordinates. Origin lies on the near plane.
  std::optional<Ray> ray(float x, float y, float *range = nullptr) const;
};

// CameraDesc — the bound viewpoint resolved for the frame.
//
//   * fieldOfView is X3D's MIN-dimension FOV (default 0.7854). A consumer maps
//     it to the shorter window dimension and derives the other axis by aspect;
//     treating it naively as vertical FOV makes wide windows look wrong.
//   * viewMatrix is first-path-resolved (documented caveat — the bound Viewpoint
//     is realistically never USE'd under two distinct frames).
//   * ortho selects the OrthoViewpoint projection in both example renderers.
struct CameraDesc {
  Mat4 viewMatrix = Mat4::identity();
  float fieldOfView = 0.7854f; // X3D min-dimension FOV.
  // §23.3.1 nearDistance / farDistance, else §23.4.4 NavigationInfo
  // (avatarSize[0] / 2, visibilityLimit), else these defaults.
  float nearPlane = 0.1f;
  float farPlane = 10000.0f;
  // farPlane came from farDistance or a non-zero visibilityLimit. False means
  // the scene sets no far limit: a host may push farPlane out to its content.
  bool farLimited = false;

  bool ortho = false;
  // OrthoViewpoint fieldOfView is an MFFloat {l,b,r,t}; surfaced here when ortho.
  std::vector<float> orthoFieldOfView;
  std::array<float, 4> orthoBounds() const;

  // True when the camera differs from the previous one handed out for the
  // same layer (camera(layer), or the previous delta() for RenderDelta).
  bool cameraChanged = false;
  std::optional<HostProjection> projection;

  // Value equality over everything above except cameraChanged.
  bool sameValue(const CameraDesc &o) const;
};

// What a picture was drawn with: the camera of a layer and the size of the surface.
struct Picture {
  CameraDesc camera;
  int width = 0, height = 0;
  std::optional<std::size_t> view{}; // the indexed view it is of, if known
};

// §23.4.5: center the authored rectangle and expand it to the viewport aspect.
struct OrthoExtents {
  double centerX, centerY, halfWidth, halfHeight;
};

OrthoExtents orthoExtents(const CameraDesc &camera, double aspect);

// cameraRay — the world-space ray through pixel (px, py) of `region` (pixel
// coordinates on the surface, lower-left origin, as viewportRegion() returns)
// for `camera`. A layered host builds one per layer under the cursor for
// X3DExecutionContext::setPointerLayerRays. A host projection starts on
// its near plane and writes the distance to its far plane to hostRange.
// Otherwise hostRange is left alone. Perspective: fieldOfView spans the
// region's shorter side. Ortho: orthoFieldOfView {l, b, r, t} (default
// -1 -1 1 1), widened along the longer side to keep the region's aspect.
Ray cameraRay(const CameraDesc &camera, const ViewportRegion &region, float px,
              float py, float *hostRange = nullptr);

// The cameraRay a pointer picks with: it starts on the near plane, and `range`
// is the world distance to the far plane. Nothing when the pixel looks away from the scene.
struct PointerRay {
  Ray ray;
  float range;
};
std::optional<PointerRay> pointerRay(const CameraDesc &camera, const ViewportRegion &region,
                                     float px, float py);

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_RENDERITEMVIEW_HPP
