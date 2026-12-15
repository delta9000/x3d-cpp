#include "LayoutFrames.hpp"

#include "FieldRead.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <string_view>
#include <utility>

namespace x3d::runtime::layout {

namespace {
template <class T> T read(const X3DNode &n, std::string_view name, T fallback) {
  const auto *f = findField(n, name);
  if (!f) return fallback;
  FieldRef<T> v(n, *f);
  return v ? *v : fallback;
}
std::shared_ptr<X3DNode> node(const X3DNode &n, std::string_view name) {
  return read<std::shared_ptr<X3DNode>>(n, name, nullptr);
}
bool isViewport(const X3DNode *n) {
  return n && x3d::nodes::X3DInterfaceRegistry::nodeImplements(
                  n, x3d::nodes::InterfaceId::X3DViewportNode);
}
} // namespace

std::shared_ptr<X3DNode> layoutOf(const X3DNode &n) {
  const auto t = n.nodeTypeName();
  if (t != "LayoutGroup" && t != "LayoutLayer") return nullptr;
  auto l = node(n, "layout");
  return l && l->nodeTypeName() == "Layout" ? l : nullptr;
}

bool isScreenText(const X3DNode &n) {
  if (n.nodeTypeName() != "Shape") return false;
  const auto geom = node(n, "geometry");
  if (!geom || geom->nodeTypeName() != "Text") return false;
  const auto fs = node(*geom, "fontStyle");
  return fs && fs->nodeTypeName() == "ScreenFontStyle";
}

bool isLayoutFrame(const X3DNode *n) {
  if (!n) return false;
  if (n->nodeTypeName() == "ScreenGroup") return true;
  if (layoutOf(*n)) return true;
  return isScreenText(*n);
}

extract::ViewportFractions outermostRectangle(const LayoutParams &p, float regionWidth,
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

LayoutParams::Unit LayoutParams::unit(const std::string &s) {
  if (s == "FRACTION") return Unit::Fraction;
  if (s == "PIXEL") return Unit::Pixel;
  return Unit::World;
}

LayoutParams::Scale LayoutParams::scale(const std::string &s) {
  if (s == "FRACTION") return Scale::Fraction;
  if (s == "PIXEL") return Scale::Pixel;
  if (s == "STRETCH") return Scale::Stretch;
  return Scale::None;
}

std::vector<std::string> LayoutParams::tokens(const X3DNode &n, const char *name) {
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

LayoutParams LayoutParams::of(const X3DNode &layout) {
  using Floats = std::vector<float>;
  LayoutParams p;
  const auto align = tokens(layout, "align");
  if (!align.empty()) p.alignX = align[0] == "LEFT" ? -1 : align[0] == "RIGHT" ? 1 : 0;
  if (align.size() > 1) p.alignY = align[1] == "BOTTOM" ? -1 : align[1] == "TOP" ? 1 : 0;
  const auto ou = tokens(layout, "offsetUnits");
  const auto su = tokens(layout, "sizeUnits");
  const auto sm = tokens(layout, "scaleMode");
  const auto off = read<Floats>(layout, "offset", {0, 0});
  const auto sz = read<Floats>(layout, "size", {1, 1});
  for (int a = 0; a < 2; ++a) {
    if (!ou.empty()) p.offsetUnit[a] = unit(ou[std::min<std::size_t>(a, ou.size() - 1)]);
    if (!su.empty()) p.sizeUnit[a] = unit(su[std::min<std::size_t>(a, su.size() - 1)]);
    if (!sm.empty()) p.scaleMode[a] = scale(sm[std::min<std::size_t>(a, sm.size() - 1)]);
    p.offset[a] = off.empty() ? 0.0f : off[std::min<std::size_t>(a, off.size() - 1)];
    p.size[a] = sz.empty() ? 0.0f : sz[std::min<std::size_t>(a, sz.size() - 1)];
  }
  return p;
}

FrameWalker::FrameWalker(const extract::CameraDesc &camera, const Surface &surface)
    : camera_(camera), view_(camera.viewMatrix), surface_(surface) {}

Mat4 FrameWalker::enter(const X3DNode &n, const Mat4 &above, const X3DNode *next) {
  // Viewport regions in force for this node's layout: an enclosing Viewport
  // grouping node, and this node's own viewport slot (Layer, LayoutLayer,
  // LayoutGroup; §35.4.3, §36.4.2).
  // A region is drawn with its own projection (ADR-0035), so it is also a
  // new outermost layout rectangle.
  if (next && isViewport(&n)) {
    viewport_ = viewport_.nested(extract::ViewportFractions::fromClipBoundary(
        read<std::vector<float>>(n, "clipBoundary", {0, 1, 0, 1})));
    rects_.clear();
  }
  if (auto vp = node(n, "viewport"); vp && isViewport(vp.get())) {
    viewport_ = viewport_.nested(extract::ViewportFractions::fromClipBoundary(
        read<std::vector<float>>(*vp, "clipBoundary", {0, 1, 0, 1})));
    rects_.clear();
  }

  const bool screenAligned = screenAlignedChild_ == &n;
  const auto type = n.nodeTypeName();
  // §36.4.5: the immediate ScreenGroup child of a zero-axis Billboard
  // uses the screen axes even when the Billboard is off the optical axis.
  screenAlignedChild_ =
      type == "Billboard" && next && next->nodeTypeName() == "ScreenGroup" &&
      read<SFVec3f>(n, "axisOfRotation", {0, 1, 0}) == SFVec3f{}
      ? next : nullptr;
  if (type == "ScreenGroup") return screenFrame(above, 1.0f, screenAligned);
  if (auto l = layoutOf(n)) return layoutFrame(*l, above);
  if (isScreenText(n)) return screenFrame(above, surface_.pixelsPerPoint);
  return above;
}

float FrameWalker::metersPerPixel(float depth) const {
  const float wpx = pixelWidth(), hpx = pixelHeight();
  if (wpx <= 0 || hpx <= 0) return 0;
  if (camera_.ortho) {
    return static_cast<float>(2.0 * extract::orthoExtents(camera_, wpx / hpx).halfHeight /
                              hpx);
  }
  const float span = 2.0f * std::max(depth, 1e-6f) * std::tan(camera_.fieldOfView * 0.5f);
  return span / std::min(wpx, hpx); // the shorter side spans fieldOfView
}

float FrameWalker::pixelWidth() const {
  return static_cast<float>(
      extract::viewportRegion(viewport_, surface_.width, surface_.height).width);
}

float FrameWalker::pixelHeight() const {
  return static_cast<float>(
      extract::viewportRegion(viewport_, surface_.width, surface_.height).height);
}

float FrameWalker::len(const SFVec3f &v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

FrameWalker::Eye FrameWalker::eyeFrame(const Mat4 &above) const {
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

FrameWalker::Eye FrameWalker::viewportFrame() const {
  // Match the default LayoutLayer camera's eye-to-plane distance. Authored
  // clip distances can narrow the visible range around a different depth.
  constexpr float defaultDepth = 10.0f;
  const float depth = camera_.nearPlane < defaultDepth && defaultDepth < camera_.farPlane
      ? defaultDepth : std::midpoint(camera_.nearPlane, camera_.farPlane);
  Eye f{{0, 0, -depth}, {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}, {1, 1, 1}};
  if (camera_.ortho && pixelWidth() > 0 && pixelHeight() > 0) {
    const auto size = extract::orthoExtents(camera_, pixelWidth() / pixelHeight());
    f.origin.x = static_cast<float>(size.centerX);
    f.origin.y = static_cast<float>(size.centerY);
  }
  return f;
}

Mat4 FrameWalker::world(const Eye &f, const SFVec3f &shift, const float scale[3]) const {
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

float FrameWalker::depthOf(const Eye &f) const { return camera_.ortho ? 1.0f : -f.origin.z; }

Mat4 FrameWalker::screenFrame(const Mat4 &above, float unitsInPixels, bool screenAligned) const {
  Eye f = eyeFrame(above);
  if (screenAligned) {
    f.axis[0] = {1, 0, 0};
    f.axis[1] = {0, 1, 0};
    f.axis[2] = {0, 0, 1};
  }
  const float s = metersPerPixel(depthOf(f)) * unitsInPixels;
  const float scale[3] = {s, s, s};
  return world(f, SFVec3f{0, 0, 0}, scale);
}

FrameWalker::Unit FrameWalker::resolveOffset(const LayoutParams &p, int a) const {
  if (p.offsetUnit[a] != Unit::World) return p.offsetUnit[a];
  for (std::size_t i = rects_.size(); i-- > 0;)
    if (rects_[i].params.offsetUnit[a] != Unit::World) return rects_[i].params.offsetUnit[a];
  return Unit::Fraction;
}

FrameWalker::Unit FrameWalker::resolveSize(const LayoutParams &p, int a) const {
  if (p.sizeUnit[a] != Unit::World) return p.sizeUnit[a];
  for (std::size_t i = rects_.size(); i-- > 0;)
    if (rects_[i].params.sizeUnit[a] != Unit::World) return rects_[i].params.sizeUnit[a];
  return Unit::Fraction;
}

Mat4 FrameWalker::layoutFrame(const X3DNode &layoutNode, const Mat4 &above) {
  const LayoutParams p = LayoutParams::of(layoutNode);
  const Eye f = rects_.empty() ? viewportFrame() : eyeFrame(above);
  const float mpp = metersPerPixel(depthOf(f));
  float parent[2];
  if (rects_.empty()) {
    parent[0] = mpp * pixelWidth();
    parent[1] = mpp * pixelHeight();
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
    rect.size[a] = su == Unit::Pixel ? p.size[a] * mpp : p.size[a] * parent[a];
    *shiftAxis[a] = static_cast<float>(align[a]) * (parent[a] - rect.size[a]) * 0.5f;
    const Unit ou = resolveOffset(p, a);
    *shiftAxis[a] += ou == Unit::Pixel ? p.offset[a] * mpp : p.offset[a] * parent[a];
  }
  Scale mode[2] = {p.scaleMode[0], p.scaleMode[1]};
  for (int a = 0; a < 2; ++a) {
    // NONE keeps the inherited scale; the outermost layout has none, so FRACTION.
    if (mode[a] == Scale::None && rects_.empty()) mode[a] = Scale::Fraction;
    if (mode[a] == Scale::Fraction) scale[a] = rect.size[a];
    if (mode[a] == Scale::Pixel) scale[a] = mpp;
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

} // namespace x3d::runtime::layout
