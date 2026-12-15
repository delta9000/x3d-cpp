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

#include "RenderItem.hpp"

#include <functional>
#include <memory>
#include <string>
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
  bool operator==(const Surface &) const = default;
};

// What a path walker needs to form layout frames: each layer's camera and the
// surface. PickSystem takes one per pick from the execution context.
struct FrameSource {
  std::function<extract::CameraDesc(const X3DNode *layer)> camera;
  Surface surface;
};

// The Layout node of a LayoutGroup or LayoutLayer, or null.
std::shared_ptr<X3DNode> layoutOf(const X3DNode &n);

// A Shape whose geometry is a Text with a ScreenFontStyle (§36.4.5): its text
// is laid out in points and drawn at a constant size on screen.
bool isScreenText(const X3DNode &n);

// Does this node give its children a frame that depends on the camera or the
// surface size?
bool isLayoutFrame(const X3DNode *n);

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

  static Unit unit(const std::string &s);
  static Scale scale(const std::string &s);
  // The reflected tokens of a generated MFEnum field.
  static std::vector<std::string> tokens(const X3DNode &n, const char *name);
  static LayoutParams of(const X3DNode &layout);
};

// The rectangle of an outermost layout (a LayoutLayer's, or the first layout
// inside a viewport region) as fractions of that region of
// regionWidth x regionHeight pixels (§36.4.1): WORLD is FRACTION there, since
// the layout has no parent. FrameWalker places the same rectangle in eye space.
extract::ViewportFractions outermostRectangle(const LayoutParams &p, float regionWidth,
                                              float regionHeight);

// Composes layout frames along one path. Construct it with the camera of the
// path's layer and the surface, then call enter() for each node from the root.
// Layout rectangles use viewport axes and a plane in eye space (§36.2.1).
// ScreenGroup and screen text use the scene placement at their own depth.
class FrameWalker {
public:
  FrameWalker(const extract::CameraDesc &camera, const Surface &surface);

  // The frame `n` gives its children, from the frame above it. `next` is the
  // child the path continues into (a viewport slot is not a child region).
  Mat4 enter(const X3DNode &n, const Mat4 &above, const X3DNode *next = nullptr);

  // Meters per pixel at eye depth `depth` (positive in front of the camera), in
  // the current viewport region.
  float metersPerPixel(float depth) const;
  float pixelWidth() const;
  float pixelHeight() const;

private:
  struct Eye {
    SFVec3f origin;
    SFVec3f axis[3]; // unit axes
    float scale[3];
  };
  static float len(const SFVec3f &v);
  Eye eyeFrame(const Mat4 &above) const;
  Eye viewportFrame() const;

  // Back to world: view^-1 * (T(origin + R·shift) R S(scale)).
  Mat4 world(const Eye &f, const SFVec3f &shift, const float scale[3]) const;
  float depthOf(const Eye &f) const;

  // ScreenGroup (§36.4.4): one unit is one pixel (or one point for screen text)
  // at the group's depth. Screen-aligned children retain the origin and use
  // an identity basis in eye space so their extent is measured in pixels.
  Mat4 screenFrame(const Mat4 &above, float unitsInPixels, bool screenAligned = false) const;

  using Unit = LayoutParams::Unit;
  using Scale = LayoutParams::Scale;
  struct Rect {
    float size[2];
    LayoutParams params;
  };
  // A WORLD unit takes the enclosing layout's unit; at the root it is FRACTION.
  Unit resolveOffset(const LayoutParams &p, int a) const;
  Unit resolveSize(const LayoutParams &p, int a) const;

  // Layout (§36.2.2, §36.4.1): a rectangle in the parent rectangle (the
  // viewport region for the outermost layout), aligned, offset and scaled.
  Mat4 layoutFrame(const X3DNode &layoutNode, const Mat4 &above);

  extract::CameraDesc camera_;
  Mat4 view_;
  Surface surface_;
  extract::ViewportFractions viewport_;
  const X3DNode *screenAlignedChild_ = nullptr;
  std::vector<Rect> rects_;
};

} // namespace x3d::runtime::layout

#endif // X3D_RUNTIME_LAYOUT_FRAMES_HPP
