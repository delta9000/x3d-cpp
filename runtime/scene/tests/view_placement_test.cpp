// view_placement_test.cpp — where the view-dependent nodes put things, checked
// against the picture: §36 layout rectangles by their place in clip space for
// flat, orthographic and off-axis wall views, Billboard by its axis and the
// viewer, VisibilitySensor by the eight corners of its box, ViewpointGroup by
// its box, and the tracked viewer pose by its rigid form.

#include "doctest/doctest.h"

#include "Billboard.hpp"
#include "CameraFit.hpp"
#include "LayoutFrames.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/VisibilitySensor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace view_placement_test {

using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

class Random {
public:
  explicit Random(unsigned seed) : engine_(seed) {}
  float in(float lo, float hi) { return std::uniform_real_distribution<float>(lo, hi)(engine_); }
  int upTo(int last) { return std::uniform_int_distribution<int>(0, last)(engine_); }
  SFVec3f vec(float lo, float hi) {
    const float x = in(lo, hi), y = in(lo, hi);
    return {x, y, in(lo, hi)};
  }
  SFRotation turn() {
    const SFVec3f axis = vec3::normalize(vec3::add(vec(-1, 1), {0.01f, 0, 0}));
    return {axis.x, axis.y, axis.z, in(-3, 3)};
  }

private:
  std::mt19937 engine_;
};

template <class... T> std::string text(const T &...v) {
  std::ostringstream out;
  out.precision(9);
  ((out << v << ' '), ...);
  return out.str();
}
inline std::string text(const SFVec3f &v) { return text(v.x, v.y, v.z); }
inline std::string text(const SFRotation &r) { return text(r.x, r.y, r.z, r.angle); }

struct ViewScene {
  X3DDocument doc;
  X3DExecutionContext ctx;
  explicit ViewScene(const std::string &body)
      : doc(codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body +
                                 "</Scene></X3D>", codec::Encoding::XML)) {
    ctx.buildSceneGraph(doc.getScene());
    ctx.buildFrom(doc.getScene());
    attachStandardRuntime(doc.getScene(), ctx);
  }
  X3DNode *def(const std::string &name) { return doc.getScene().defs.at(name).get(); }
};

// A rectangle in fractions of the picture.
struct Rect {
  float centre[2] = {0.5f, 0.5f}, size[2] = {1, 1};
};

inline float fromClip(const Mat4 &m, const SFVec3f &p, int axis) {
  const float w = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
  const float v = m.m[axis] * p.x + m.m[4 + axis] * p.y + m.m[8 + axis] * p.z + m.m[12 + axis];
  return 0.5f + 0.5f * v / w;
}

} // namespace view_placement_test

using namespace view_placement_test;

TEST_CASE("layout rectangles and screen units land on the same pixels in every view") {
  Random random(3);
  for (int i = 0; i < 300; ++i) {
    CAPTURE(i);
    layout::Surface surface{4 * (50 + random.upTo(200)), 4 * (50 + random.upTo(200))};
    extract::CameraDesc camera;
    const Mat4 pose = Mat4::translation(random.vec(-5, 5)) * Mat4::rotation(random.turn());
    camera.viewMatrix = pose.inverse();
    const int kind = i % 3;
    CAPTURE(kind);

    // The group's own viewport takes a part of the surface, with its own projection.
    const bool part = i % 2 != 0;
    const float region[2] = {part ? 0.5f * surface.width : surface.width,
                             part ? 0.25f * surface.height : surface.height};
    Mat4 clip, whole; // of the region, and of the surface
    if (kind == 2) { // a wall seen by an eye that is not at its middle
      const Mat4 wall = pose;
      const float w = random.in(1, 6), h = random.in(1, 6), away = random.in(1, 4);
      const float x = random.in(-w, 0), y = random.in(-h, 0);
      const SFVec3f ll = wall.transformPoint({x, y, -away});
      const SFVec3f lr = wall.transformPoint({x + w, y, -away});
      const SFVec3f ul = wall.transformPoint({x, y + h, -away});
      const SFVec3f eye = wall.transformPoint({0, 0, 0});
      clip = extract::offAxisProjection(eye, ll, lr, ul, 0.1, 100, true) *
             extract::offAxisView(eye, ll, lr, ul);
      surface.clip = whole = clip;
      surface.eye = eye;
    } else {
      camera.fieldOfView = random.in(0.3f, 1.5f);
      camera.ortho = kind == 1;
      if (camera.ortho) camera.orthoFieldOfView = {-1.5f, -1, 2, 3};
      const auto view = [&](float w, float h) {
        return extract::projection(camera, w / h) * camera.viewMatrix;
      };
      clip = view(region[0], region[1]);
      whole = view(static_cast<float>(surface.width), static_cast<float>(surface.height));
    }

    // Two layouts, one in the other, in fractions or pixels.
    const char *names[2][3] = {{"LEFT", "CENTER", "RIGHT"}, {"BOTTOM", "CENTER", "TOP"}};
    std::string xml[2];
    Rect want[2];
    for (int level = 0; level < 2; ++level) {
      Rect outer = level ? want[0] : Rect{};
      std::string align, offset, offsetUnits, size, sizeUnits;
      for (int a = 0; a < 2; ++a) {
        const bool sizePx = random.upTo(1) != 0, offsetPx = random.upTo(1) != 0;
        const int side = random.upTo(2);
        const float s = random.in(0.2f, 0.9f), o = random.in(-0.2f, 0.2f);
        const float px = outer.size[a] * region[a];
        align += std::string("\"") + names[a][side] + "\" ";
        sizeUnits += sizePx ? "\"PIXEL\" " : "\"FRACTION\" ";
        offsetUnits += offsetPx ? "\"PIXEL\" " : "\"FRACTION\" ";
        size += text(sizePx ? s * px : s);
        offset += text(offsetPx ? o * px : o);
        want[level].size[a] = s * outer.size[a];
        want[level].centre[a] = outer.centre[a] +
                                (static_cast<float>(side - 1) * (1 - s) / 2 + o) * outer.size[a];
      }
      xml[level] = "<Layout containerField='layout' align='" + align + "' offset='" + offset +
                   "' offsetUnits='" + offsetUnits + "' size='" + size + "' sizeUnits='" +
                   sizeUnits + "' scaleMode='\"FRACTION\" \"FRACTION\"'/>";
    }
    auto doc = codec::parseDocument(
        "<X3D profile='Full' version='4.0'><Scene><LayoutGroup DEF='Outer'>" +
        std::string(part ? "<Viewport containerField='viewport' clipBoundary='0.25 0.75 0.5 0.75'/>" : "") +
        xml[0] + "<LayoutGroup DEF='Inner'>" + xml[1] +
        "</LayoutGroup></LayoutGroup><ScreenGroup DEF='Screen'/></Scene></X3D>");
    const auto &defs = doc.getScene().defs;
    layout::FrameWalker walker(camera, surface);
    Mat4 frame[2];
    frame[0] = walker.enter(*defs.at("Outer"), Mat4::identity(), defs.at("Inner").get());
    frame[1] = walker.enter(*defs.at("Inner"), frame[0]);
    for (int level = 0; level < 2; ++level)
      for (int a = 0; a < 2; ++a) {
        CAPTURE(level);
        CAPTURE(a);
        const Mat4 toClip = clip * frame[level];
        for (const float x : {-0.5f, 0.5f})
          for (const float y : {-0.5f, 0.5f})
            CHECK(fromClip(toClip, {x, y, 0}, a) ==
                  doctest::Approx(want[level].centre[a] + (a ? y : x) * want[level].size[a])
                      .epsilon(0.002));
      }

    // §36.4.4: a ScreenGroup that faces the view has units of one pixel.
    layout::FrameWalker screen(camera, surface);
    const Mat4 above = pose * Mat4::translation({random.in(-1, 1), random.in(-1, 1), random.in(-9, -3)}) *
                       Mat4::scale(random.vec(0.5f, 3));
    const Mat4 toClip = whole * screen.enter(*defs.at("Screen"), above);
    const auto pixel = [&](const SFVec3f &p, int axis) {
      return (fromClip(toClip, p, axis) - fromClip(toClip, {}, axis)) *
             static_cast<float>(axis ? surface.height : surface.width);
    };
    CHECK(pixel({40, 0, 0}, 0) == doctest::Approx(40).epsilon(0.002));
    CHECK(pixel({0, -30, 0}, 1) == doctest::Approx(-30).epsilon(0.002));
  }
}

TEST_CASE("a Billboard turns about its axis, or squarely to the viewer") {
  Random random(4);
  for (int i = 0; i < 400; ++i) {
    CAPTURE(i);
    const Mat4 parent = Mat4::translation(random.vec(-5, 5)) * Mat4::rotation(random.turn()) *
                        Mat4::scale(random.vec(0.4f, 3));
    const SFVec3f viewer = random.vec(-9, 9), up = vec3::normalize(random.vec(-1, 1));
    const bool free = i % 2 != 0;
    const SFVec3f axis = free ? SFVec3f{} : vec3::scale(random.vec(-1, 1), 3);
    const Mat4 turn = billboardLocalMatrix(parent, parent.transformPoint(viewer),
                                           parent.transformDirection(up), axis);
    const SFVec3f x = turn.transformDirection({1, 0, 0}), y = turn.transformDirection({0, 1, 0});
    const SFVec3f z = turn.transformDirection({0, 0, 1}), toViewer = vec3::normalize(viewer);
    CHECK(vec3::length(vec3::sub(vec3::cross(x, y), z)) < 1e-4f);
    CHECK(vec3::length(x) == doctest::Approx(1));
    CHECK(vec3::length(y) == doctest::Approx(1));
    if (free) {
      if (std::fabs(vec3::dot(up, toViewer)) > 0.99f) continue;
      CHECK(vec3::dot(z, toViewer) > 0.9999f);
      CHECK(std::fabs(vec3::dot(x, up)) < 1e-3f);
      CHECK(vec3::dot(y, up) > 0);
      continue;
    }
    // The axis stays, and the front shares a half plane with the viewer.
    const SFVec3f a = vec3::normalize(axis);
    const auto off = [&](const SFVec3f &v) { return vec3::sub(v, vec3::scale(a, vec3::dot(v, a))); };
    if (vec3::length(off(toViewer)) < 0.05f || vec3::length(off({0, 0, 1})) < 0.05f) continue;
    CHECK(vec3::length(vec3::sub(turn.transformDirection(a), a)) < 1e-4f);
    CHECK(vec3::dot(vec3::normalize(off(z)), vec3::normalize(off(toViewer))) > 0.9999f);
  }
}

TEST_CASE("VisibilitySensor sees a box unless one side of the view cuts off all its corners") {
  Random random(6);
  int seen = 0, hidden = 0;
  for (int i = 0; i < 400; ++i) {
    CAPTURE(i);
    const bool ortho = i % 2 != 0;
    const SFVec3f from = random.vec(-3, 3), at = random.vec(-9, 9), scale = random.vec(0.3f, 3);
    const SFVec3f centre = random.vec(-1, 1), size = random.vec(0.2f, 3);
    const SFRotation look = random.turn(), turned = random.turn();
    const float fov = random.in(0.4f, 1.6f);
    const int width = 200 + random.upTo(800), height = 200 + random.upTo(800);
    const float aspect = static_cast<float>(width) / static_cast<float>(height);
    ViewScene w("<" + std::string(ortho ? "OrthoViewpoint" : "Viewpoint") + " position='" + text(from) +
                "' orientation='" + text(look) + "' fieldOfView='" +
                (ortho ? "-3 -1 2 4" : text(fov)) + "'/><Transform translation='" + text(at) +
                "' rotation='" + text(turned) + "' scale='" + text(scale) +
                "'><VisibilitySensor DEF='S' center='" + text(centre) + "' size='" + text(size) +
                "'/></Transform>");
    w.ctx.setSurface({width, height});
    w.ctx.tick(1.0);

    const Mat4 toEye = (Mat4::translation(from) * Mat4::rotation(look)).inverse() *
                       Mat4::translation(at) * Mat4::rotation(turned) * Mat4::scale(scale);
    // How far each corner is inside each side of the view.
    std::array<float, 5> best;
    best.fill(-1e9f);
    for (int corner = 0; corner < 8; ++corner) {
      const SFVec3f p = toEye.transformPoint({centre.x + (corner & 1 ? 0.5f : -0.5f) * size.x,
                                              centre.y + (corner & 2 ? 0.5f : -0.5f) * size.y,
                                              centre.z + (corner & 4 ? 0.5f : -0.5f) * size.z});
      float left, right, bottom, top;
      if (ortho) { // 5 by 5, about (-0.5, 1.5), widened to the surface
        const float halfW = 2.5f * std::max(1.0f, aspect), halfH = 2.5f * std::max(1.0f, 1 / aspect);
        left = -0.5f - halfW, right = -0.5f + halfW, bottom = 1.5f - halfH, top = 1.5f + halfH;
      } else {
        right = -p.z * std::tan(fov / 2) * std::max(1.0f, aspect), left = -right;
        top = -p.z * std::tan(fov / 2) * std::max(1.0f, 1 / aspect), bottom = -top;
      }
      const float inside[5] = {-p.z, p.x - left, right - p.x, p.y - bottom, top - p.y};
      for (int side = 0; side < 5; ++side) best[side] = std::max(best[side], inside[side]);
    }
    const float least = *std::min_element(best.begin(), best.end());
    if (std::fabs(least) < 1e-3f) continue;
    ++(least > 0 ? seen : hidden);
    CHECK(dynamic_cast<VisibilitySensor &>(*w.def("S")).getIsActive() == (least > 0));
  }
  CHECK(seen > 80);
  CHECK(hidden > 80);
}

TEST_CASE("a ViewpointGroup is in range while the viewer is in its box") {
  // A box from (9, 18, 27) to (11, 22, 33) in the group's frame, which is moved.
  const SFVec3f middle{10, 20, 30}, half{1, 2, 3};
  for (int axis = 0; axis < 3; ++axis)
    for (const float side : {-1.0f, 1.0f})
      for (const bool inside : {true, false}) {
        CAPTURE(axis);
        CAPTURE(side);
        CAPTURE(inside);
        const float reach = side * (inside ? 0.95f : 1.05f);
        const SFVec3f eye{middle.x + 5 + half.x * (axis == 0 ? reach : 0.9f),
                          middle.y + half.y * (axis == 1 ? reach : -0.9f),
                          middle.z + half.z * (axis == 2 ? reach : 0.9f)};
        ViewScene w("<Viewpoint DEF='Here' position='" + text(eye) +
                    "'/><Transform translation='5 0 0'><ViewpointGroup center='10 20 30' size='2 4 6'>"
                    "<Viewpoint DEF='Listed'/></ViewpointGroup></Transform>");
        w.ctx.tick(1.0);
        REQUIRE(w.ctx.boundViewpoint() == w.def("Here"));
        const auto groups = w.ctx.viewpointGroupsOf(w.def("Listed"));
        REQUIRE(groups.size() == 1);
        CHECK(groups[0].inRange == inside);
      }
}

TEST_CASE("a tracked viewer pose is squared up when nearly rigid and refused otherwise") {
  Random random(8);
  const auto rigid = [](const Mat4 &m) { return X3DExecutionContext::rigidViewerPose(m); };
  for (int i = 0; i < 100; ++i) {
    CAPTURE(i);
    const Mat4 pose = Mat4::translation(random.vec(-50, 50)) * Mat4::rotation(random.turn());
    Mat4 loose = pose;
    for (const int e : {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 15}) loose.m[e] += random.in(-3e-4f, 3e-4f);
    const auto squared = rigid(loose);
    REQUIRE(squared);
    for (int e = 0; e < 16; ++e) CHECK(std::fabs(squared->m[e] - pose.m[e]) < 1.5e-3f);
    for (const int e : {3, 7, 11}) CHECK(squared->m[e] == 0);
    CHECK(squared->m[15] == 1);
    const SFVec3f x = squared->transformDirection({1, 0, 0}), y = squared->transformDirection({0, 1, 0});
    const SFVec3f z = squared->transformDirection({0, 0, 1});
    CHECK(std::fabs(vec3::dot(x, y)) < 1e-6f);
    CHECK(std::fabs(vec3::length(x) - 1) < 1e-6f);
    CHECK(std::fabs(vec3::length(y) - 1) < 1e-6f);
    CHECK(vec3::length(vec3::sub(vec3::cross(x, y), z)) < 1e-6f);

    // Off by several times the tolerance in one way.
    for (int e : {3, 7, 11, 15}) {
      for (const float by : {-4e-3f, 4e-3f}) {
        Mat4 bad = pose;
        bad.m[e] += by;
        CHECK_FALSE(rigid(bad));
      }
    }
    for (int c = 0; c < 3; ++c) {
      Mat4 shear = Mat4::identity(), stretch = shear, mirror = shear;
      shear.m[4 * c + (c + 1) % 3] = 4e-3f;
      stretch.m[5 * c] = 1.004f;
      mirror.m[5 * c] = -1;
      CHECK_FALSE(rigid(pose * shear));
      CHECK_FALSE(rigid(pose * stretch));
      CHECK_FALSE(rigid(pose * mirror));
    }
  }
}
