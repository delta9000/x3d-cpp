// LayoutFrames.hpp — ISO/IEC 19775-1 §36 Layout component frames. LayoutGroup
// (with a Layout), LayoutLayer, ScreenGroup and Shapes whose Text uses a
// ScreenFontStyle place their children in screen-relative units, so their frames
// depend on the layer's camera and on the size of the drawing surface in pixels.
// FrameWalker composes those frames along a root..node path in eye space; the
// extractor and PickSystem both use it, so drawn and picked geometry agree.
// Billboard, the other view-dependent grouping node, stays with its own walkers.
// namespace x3d::runtime::layout. See ADR-0081.
#ifndef X3D_RUNTIME_LAYOUT_FRAMES_HPP
#define X3D_RUNTIME_LAYOUT_FRAMES_HPP

#include "FieldRead.hpp"
#include "NodeKind.hpp"
#include "Vec3.hpp"
#include "RenderItemView.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <numeric>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime::layout {

using x3d::nodes::X3DNode;
using x3d::core::SFVec3f;

// The drawing surface the host renders into. Layout PIXEL units, ScreenGroup and
// ScreenFontStyle are measured against it. pixelsPerPoint converts
// ScreenFontStyle.pointSize (1/72 inch) to pixels; 96/72 is the CSS reference.
struct Surface {
  int width = 800;
  int height = 600;
  float pixelsPerPoint = 96.0f / 72.0f;
  std::optional<Mat4> clip{};
  SFVec3f eye{};
  bool operator==(const Surface &) const = default;
};

// What a path walker needs to form layout frames: each layer's camera and the
// surface. PickSystem takes one per pick from the execution context.
struct FrameSource {
  std::function<extract::CameraDesc(const X3DNode *layer)> camera;
  Surface surface;
};

namespace detail {
template <class T> T read(const X3DNode &n, std::string_view name, T fallback) {
  const auto *f = findField(n, name);
  if (!f) return fallback;
  FieldRef<T> v(n, *f);
  return v ? *v : fallback;
}
inline std::shared_ptr<X3DNode> node(const X3DNode &n, std::string_view name) {
  return read<std::shared_ptr<X3DNode>>(n, name, nullptr);
}
inline bool isViewport(const X3DNode *n) {
  return n && x3d::nodes::X3DInterfaceRegistry::nodeImplements(
                  n, x3d::nodes::InterfaceId::X3DViewportNode);
}
} // namespace detail

// The Layout node of a LayoutGroup or LayoutLayer, or null.
inline std::shared_ptr<X3DNode> layoutOf(const X3DNode &n) {
  const auto t = n.nodeTypeName();
  if (t != "LayoutGroup" && t != "LayoutLayer") return nullptr;
  auto l = detail::node(n, "layout");
  return l && l->nodeTypeName() == "Layout" ? l : nullptr;
}

// A Shape whose geometry is a Text with a ScreenFontStyle (§36.4.5): its text
// is laid out in points and drawn at a constant size on screen.
inline bool isScreenText(const X3DNode &n) {
  if (n.nodeTypeName() != "Shape") return false;
  const auto geom = detail::node(n, "geometry");
  if (!geom || geom->nodeTypeName() != "Text") return false;
  const auto fs = detail::node(*geom, "fontStyle");
  return fs && fs->nodeTypeName() == "ScreenFontStyle";
}

// Does this node give its children a frame that depends on the camera or the
// surface size?
inline bool isLayoutFrame(const X3DNode *n) {
  if (!n) return false;
  if (!hasNodeKind(n, kKindLayoutFrameSource)) return isScreenText(*n);
  if (n->nodeTypeName() == "ScreenGroup") return true;
  return layoutOf(*n) != nullptr;
}

// The parsed fields of one Layout node (§36.4.1). One value applies to both axes,
// except align, whose missing vertical entry is CENTER.
struct LayoutParams {
  enum class Unit { World, Fraction, Pixel };
  enum class Scale { None, Fraction, Pixel, Stretch };
  int alignX = 0, alignY = 0; // -1 LEFT/BOTTOM, 0 CENTER, +1 RIGHT/TOP
  Unit offsetUnit[2] = {Unit::World, Unit::World};
  float offset[2] = {0, 0};
  Unit sizeUnit[2] = {Unit::World, Unit::World};
  float size[2] = {1, 1};
  Scale scaleMode[2] = {Scale::None, Scale::None};

  static Unit unit(const std::string &s) {
    if (s == "FRACTION") return Unit::Fraction;
    if (s == "PIXEL") return Unit::Pixel;
    return Unit::World;
  }
  static Scale scale(const std::string &s) {
    if (s == "FRACTION") return Scale::Fraction;
    if (s == "PIXEL") return Scale::Pixel;
    if (s == "STRETCH") return Scale::Stretch;
    return Scale::None;
  }
  // The reflected tokens of a generated MFEnum field.
  static std::vector<std::string> tokens(const X3DNode &n, const char *name) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : enumToken(n, name)) {
      if (c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == ',' || c == '"') {
        if (!cur.empty()) out.push_back(std::move(cur)), cur.clear();
      } else {
        cur.push_back(c);
      }
    }
    if (!cur.empty()) out.push_back(std::move(cur));
    return out;
  }
  static LayoutParams of(const X3DNode &layout) {
    using Floats = std::vector<float>;
    LayoutParams p;
    const auto align = tokens(layout, "align");
    if (!align.empty()) p.alignX = align[0] == "LEFT" ? -1 : align[0] == "RIGHT" ? 1 : 0;
    if (align.size() > 1) p.alignY = align[1] == "BOTTOM" ? -1 : align[1] == "TOP" ? 1 : 0;
    const auto ou = tokens(layout, "offsetUnits");
    const auto su = tokens(layout, "sizeUnits");
    const auto sm = tokens(layout, "scaleMode");
    const auto off = detail::read<Floats>(layout, "offset", {0, 0});
    const auto sz = detail::read<Floats>(layout, "size", {1, 1});
    for (int a = 0; a < 2; ++a) {
      if (!ou.empty()) p.offsetUnit[a] = unit(ou[std::min<std::size_t>(a, ou.size() - 1)]);
      if (!su.empty()) p.sizeUnit[a] = unit(su[std::min<std::size_t>(a, su.size() - 1)]);
      if (!sm.empty()) p.scaleMode[a] = scale(sm[std::min<std::size_t>(a, sm.size() - 1)]);
      p.offset[a] = off.empty() ? 0.0f : off[std::min<std::size_t>(a, off.size() - 1)];
      p.size[a] = sz.empty() ? 0.0f : sz[std::min<std::size_t>(a, sz.size() - 1)];
    }
    return p;
  }
};

// The rectangle of an outermost layout (a LayoutLayer's, or the first layout
// inside a viewport region) as fractions of that region of
// regionWidth x regionHeight pixels (§36.4.1): WORLD is FRACTION there, since
// the layout has no parent. FrameWalker places the same rectangle in eye space.
inline extract::ViewportFractions outermostRectangle(const LayoutParams &p, float regionWidth,
                                                     float regionHeight) {
  using Unit = LayoutParams::Unit;
  const float pixels[2] = {regionWidth, regionHeight};
  const int align[2] = {p.alignX, p.alignY};
  float low[2], high[2];
  for (int a = 0; a < 2; ++a) {
    const auto fraction = [&](Unit u, float v) {
      return u == Unit::Pixel ? (pixels[a] > 0 ? v / pixels[a] : 0.0f) : v;
    };
    const float size = fraction(p.sizeUnit[a], p.size[a]);
    const float centre = 0.5f + static_cast<float>(align[a]) * (1.0f - size) * 0.5f +
                         fraction(p.offsetUnit[a], p.offset[a]);
    low[a] = centre - size * 0.5f;
    high[a] = centre + size * 0.5f;
  }
  return {low[0], high[0], low[1], high[1]};
}

// Composes layout frames along one path. Construct it with the camera of the
// path's layer and the surface, then call enter() for each node from the root.
// Layout rectangles use viewport axes and a plane in eye space (§36.2.1).
// ScreenGroup and screen text use the scene placement at their own depth.
class FrameWalker {
public:
  FrameWalker(const extract::CameraDesc &camera, const Surface &surface)
      : camera_(camera), view_(camera.viewMatrix), surface_(surface) {
    if (!surface.clip) return;
    // Inverse clip X and Y span the wall even for an asymmetric frustum.
    const auto inv = surface.clip->tryInverse();
    if (!inv) return;
    const auto &m = inv->m;
    const auto x = vec3::normalize(SFVec3f{m[0], m[1], m[2]});
    const auto y = vec3::normalize(SFVec3f{m[4], m[5], m[6]});
    const auto z = vec3::cross(x, y);
    if (len(z) < 0.999f) return;
    const auto &e = surface.eye;
    view_ = Mat4{{x.x,y.x,z.x,0, x.y,y.y,z.y,0, x.z,y.z,z.z,0,
                  -vec3::dot(x,e),-vec3::dot(y,e),-vec3::dot(z,e),1}};
    projection_ = *surface.clip * view_.inverse();
    camera_.ortho = projection_->m[11] == 0;
  }

  // The frame `n` gives its children, from the frame above it. `next` is the
  // child the path continues into (a viewport slot is not a child region).
  Mat4 enter(const X3DNode &n, const Mat4 &above, const X3DNode *next = nullptr) {
    if (!hasNodeKind(&n, kKindLayoutFrameSource)) {
      screenAlignedChild_ = nullptr;
      return isScreenText(n) ? screenFrame(above, surface_.pixelsPerPoint) : above;
    }
    enterRegion(n, next);
    const bool screenAligned = screenAlignedChild_ == &n;
    const auto type = n.nodeTypeName();
    // §36.4.5: the immediate ScreenGroup child of a zero-axis Billboard
    // uses the screen axes even when the Billboard is off the optical axis.
    screenAlignedChild_ =
        type == "Billboard" && next && next->nodeTypeName() == "ScreenGroup" &&
        detail::read<SFVec3f>(n, "axisOfRotation", {0, 1, 0}) == SFVec3f{}
        ? next : nullptr;
    if (type == "ScreenGroup") return screenFrame(above, 1.0f, screenAligned);
    if (auto l = layoutOf(n)) return layoutFrame(*l, above);
    return above;
  }

  // Apply the viewport regions of `n` alone. enter() does so too.
  void enterRegion(const X3DNode &n, const X3DNode *next) {
    // Viewport regions in force for this node's layout: an enclosing Viewport
    // grouping node, and this node's own viewport slot (Layer, LayoutLayer,
    // LayoutGroup; §35.4.3, §36.4.2).
    // A region is drawn with its own projection (ADR-0035), so it is also a
    // new outermost layout rectangle.
    if (next && detail::isViewport(&n)) {
      viewport_ = viewport_.nested(extract::ViewportFractions::fromClipBoundary(
          detail::read<std::vector<float>>(n, "clipBoundary", {0, 1, 0, 1})));
      rects_.clear();
    }
    if (auto vp = detail::node(n, "viewport"); vp && detail::isViewport(vp.get())) {
      viewport_ = viewport_.nested(extract::ViewportFractions::fromClipBoundary(
          detail::read<std::vector<float>>(*vp, "clipBoundary", {0, 1, 0, 1})));
      rects_.clear();
    }
  }

  /// Continue in this viewport region of the surface.
  void setRegion(const extract::ViewportFractions &region) {
    viewport_ = region;
    rects_.clear();
  }

  // Meters per pixel at eye depth `depth` (positive in front of the camera), in
  // the current viewport region.
  float metersPerPixel(float depth, int axis = 1) const {
    const float wpx = pixelWidth(), hpx = pixelHeight();
    if (wpx <= 0 || hpx <= 0) return 0;
    if (projection_) {
      const auto &p = projection_->m;
      const float w = std::max(1e-6f, p[15] - depth * p[11]);
      return 2 * w / (std::abs(p[5 * axis]) * (axis ? hpx : wpx));
    }
    if (camera_.ortho) {
      return static_cast<float>(2.0 * extract::orthoExtents(camera_, wpx / hpx).halfHeight /
                                hpx);
    }
    const float span = 2.0f * std::max(depth, 1e-6f) * std::tan(camera_.fieldOfView * 0.5f);
    return span / std::min(wpx, hpx); // the shorter side spans fieldOfView
  }
  float pixelWidth() const {
    return static_cast<float>(
        extract::viewportRegion(viewport_, surface_.width, surface_.height).width);
  }
  float pixelHeight() const {
    return static_cast<float>(
        extract::viewportRegion(viewport_, surface_.width, surface_.height).height);
  }

private:
  struct Eye {
    SFVec3f origin;
    SFVec3f axis[3]; // unit axes
    float scale[3];
  };
  static float len(const SFVec3f &v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
  Eye eyeFrame(const Mat4 &above) const {
    const Mat4 e = view_ * above;
    Eye f;
    f.origin = SFVec3f{e.m[12], e.m[13], e.m[14]};
    for (int c = 0; c < 3; ++c) {
      SFVec3f col{e.m[c * 4], e.m[c * 4 + 1], e.m[c * 4 + 2]};
      const float l = len(col);
      f.scale[c] = l;
      f.axis[c] = l > 0 ? SFVec3f{col.x / l, col.y / l, col.z / l}
                        : SFVec3f{c == 0 ? 1.0f : 0.0f, c == 1 ? 1.0f : 0.0f, c == 2 ? 1.0f : 0.0f};
    }
    return f;
  }
  Eye viewportFrame() const {
    // Match the default LayoutLayer camera's eye-to-plane distance. Authored
    // clip distances can narrow the visible range around a different depth.
    constexpr float defaultDepth = 10.0f;
    const float depth = camera_.nearPlane < defaultDepth && defaultDepth < camera_.farPlane
        ? defaultDepth : std::midpoint(camera_.nearPlane, camera_.farPlane);
    Eye f{{0, 0, -depth}, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {1, 1, 1}};
    if (projection_) {
      const auto &p = projection_->m;
      f.origin.x = (depth * p[8] - p[12]) / p[0];
      f.origin.y = (depth * p[9] - p[13]) / p[5];
    } else if (camera_.ortho && pixelWidth() > 0 && pixelHeight() > 0) {
      const auto size = extract::orthoExtents(camera_, pixelWidth() / pixelHeight());
      f.origin.x = static_cast<float>(size.centerX);
      f.origin.y = static_cast<float>(size.centerY);
    }
    return f;
  }

  // Back to world: view^-1 * (T(origin + R·shift) R S(scale)).
  Mat4 world(const Eye &f, const SFVec3f &shift, const float scale[3]) const {
    Mat4 e = Mat4::identity();
    for (int c = 0; c < 3; ++c) {
      e.m[c * 4] = f.axis[c].x * scale[c];
      e.m[c * 4 + 1] = f.axis[c].y * scale[c];
      e.m[c * 4 + 2] = f.axis[c].z * scale[c];
    }
    e.m[12] = f.origin.x + f.axis[0].x * shift.x + f.axis[1].x * shift.y;
    e.m[13] = f.origin.y + f.axis[0].y * shift.x + f.axis[1].y * shift.y;
    e.m[14] = f.origin.z + f.axis[0].z * shift.x + f.axis[1].z * shift.y;
    return view_.inverse() * e;
  }
  float depthOf(const Eye &f) const { return camera_.ortho ? 1.0f : -f.origin.z; }

  // ScreenGroup (§36.4.4): one unit is one pixel (or one point for screen text)
  // at the group's depth. Screen-aligned children retain the origin and use
  // an identity basis in eye space so their extent is measured in pixels.
  Mat4 screenFrame(const Mat4 &above, float unitsInPixels, bool screenAligned = false) const {
    Eye f = eyeFrame(above);
    if (screenAligned) {
      f.axis[0] = {1, 0, 0};
      f.axis[1] = {0, 1, 0};
      f.axis[2] = {0, 0, 1};
    }
    const float s = metersPerPixel(depthOf(f)) * unitsInPixels;
    const float scale[3] = {metersPerPixel(depthOf(f), 0) * unitsInPixels, s, s};
    return world(f, SFVec3f{0, 0, 0}, scale);
  }

  using Unit = LayoutParams::Unit;
  using Scale = LayoutParams::Scale;
  struct Rect {
    float size[2];
    LayoutParams params;
  };
  // A WORLD unit takes the enclosing layout's unit; at the root it is FRACTION.
  Unit resolveOffset(const LayoutParams &p, int a) const {
    if (p.offsetUnit[a] != Unit::World) return p.offsetUnit[a];
    for (std::size_t i = rects_.size(); i-- > 0;)
      if (rects_[i].params.offsetUnit[a] != Unit::World) return rects_[i].params.offsetUnit[a];
    return Unit::Fraction;
  }
  Unit resolveSize(const LayoutParams &p, int a) const {
    if (p.sizeUnit[a] != Unit::World) return p.sizeUnit[a];
    for (std::size_t i = rects_.size(); i-- > 0;)
      if (rects_[i].params.sizeUnit[a] != Unit::World) return rects_[i].params.sizeUnit[a];
    return Unit::Fraction;
  }

  // Layout (§36.2.2, §36.4.1): a rectangle in the parent rectangle (the
  // viewport region for the outermost layout), aligned, offset and scaled.
  Mat4 layoutFrame(const X3DNode &layoutNode, const Mat4 &above) {
    const LayoutParams p = LayoutParams::of(layoutNode);
    const Eye f = rects_.empty() ? viewportFrame() : eyeFrame(above);
    const float mpp[] = {metersPerPixel(depthOf(f), 0), metersPerPixel(depthOf(f))};
    float parent[2];
    if (rects_.empty()) {
      parent[0] = mpp[0] * pixelWidth();
      parent[1] = mpp[1] * pixelHeight();
    } else {
      parent[0] = rects_.back().size[0];
      parent[1] = rects_.back().size[1];
    }
    Rect rect{{0, 0}, p};
    SFVec3f shift{0, 0, 0};
    float *shiftAxis[2] = {&shift.x, &shift.y};
    const int align[2] = {p.alignX, p.alignY};
    float scale[3] = {f.scale[0], f.scale[1], 1.0f}; // depth keeps eye meters
    for (int a = 0; a < 2; ++a) {
      const Unit su = resolveSize(p, a);
      rect.size[a] = su == Unit::Pixel ? p.size[a] * mpp[a] : p.size[a] * parent[a];
      *shiftAxis[a] = static_cast<float>(align[a]) * (parent[a] - rect.size[a]) * 0.5f;
      const Unit ou = resolveOffset(p, a);
      *shiftAxis[a] += ou == Unit::Pixel ? p.offset[a] * mpp[a] : p.offset[a] * parent[a];
    }
    Scale mode[2] = {p.scaleMode[0], p.scaleMode[1]};
    for (int a = 0; a < 2; ++a) {
      // NONE keeps the inherited scale; the outermost layout has none, so FRACTION.
      if (mode[a] == Scale::None && rects_.empty()) mode[a] = Scale::Fraction;
      if (mode[a] == Scale::Fraction) scale[a] = rect.size[a];
      if (mode[a] == Scale::Pixel) scale[a] = mpp[a];
    }
    // STRETCH keeps the aspect ratio: it takes the other axis's scale, or, with
    // both axes STRETCH, the larger rectangle side for both.
    if (mode[0] == Scale::Stretch && mode[1] == Scale::Stretch)
      scale[0] = scale[1] = std::max(rect.size[0], rect.size[1]);
    else if (mode[0] == Scale::Stretch)
      scale[0] = scale[1];
    else if (mode[1] == Scale::Stretch)
      scale[1] = scale[0];
    rects_.push_back(rect);
    return world(f, shift, scale);
  }

  extract::CameraDesc camera_;
  Mat4 view_;
  std::optional<Mat4> projection_;
  Surface surface_;
  extract::ViewportFractions viewport_;
  const X3DNode *screenAlignedChild_ = nullptr;
  std::vector<Rect> rects_;
};

} // namespace x3d::runtime::layout

#endif // X3D_RUNTIME_LAYOUT_FRAMES_HPP
