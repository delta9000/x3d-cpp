// pick_sensor_surface_test.cpp — what the §38 pick sensors report about a
// surface, against answers worked out in the world frame: crossing points,
// normals and texture coordinates under any placement, segments that lie in a
// polygon, flat targets, targets of a millimetre, and which PickableGroups hold.

#include "doctest/doctest.h"

#include "Mat4.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DParse.hpp"
#include "X3DScene.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/LinePickSensor.hpp"
#include "x3d/nodes/PointPickSensor.hpp"
#include "x3d/nodes/PrimitivePickSensor.hpp"
#include "x3d/nodes/VolumePickSensor.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace pick_sensor_surface_test {

using namespace x3d;
using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

struct PickScene {
  X3DDocument doc;
  X3DExecutionContext ctx;
  explicit PickScene(const std::string &body)
      : doc(codec::parseDocument("<X3D profile='Full' version='4.0'><Scene>" + body +
                                 "</Scene></X3D>", codec::Encoding::XML)) {
    Scene &scene = doc.getScene();
    ctx.buildSceneGraph(scene);
    ctx.buildFrom(scene);
    attachStandardRuntime(scene, ctx);
    ctx.tick(1.0);
  }
  X3DNode *def(const std::string &name) { return doc.getScene().defs.at(name).get(); }
  template <class T = LinePickSensor> T &sensor(const std::string &name = "S") {
    return dynamic_cast<T &>(*def(name));
  }
};

inline std::string text(const SFVec3f &v) {
  std::ostringstream out;
  out.precision(9);
  out << v.x << ' ' << v.y << ' ' << v.z;
  return out.str();
}

inline std::string segment(const SFVec3f &a, const SFVec3f &b) {
  return "<IndexedLineSet containerField='pickingGeometry' coordIndex='0 1 -1'>"
         "<Coordinate point='" + text(a) + ", " + text(b) + "'/></IndexedLineSet>";
}

inline std::string linePick(const SFVec3f &a, const SFVec3f &b, const std::string &target,
                            const std::string &type = "GEOMETRY") {
  return "<LinePickSensor DEF='S' sortOrder='ALL' intersectionType='" + type + "'>" +
         segment(a, b) + "<Shape containerField='pickTarget'>" + target +
         "</Shape></LinePickSensor>";
}

inline bool close(const SFVec3f &a, const SFVec3f &b, float eps = 1e-3f) {
  return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

inline void checkPoints(const MFVec3f &got, const std::vector<SFVec3f> &want) {
  REQUIRE(got.size() == want.size());
  for (std::size_t i = 0; i < want.size(); ++i) {
    CAPTURE(text(got[i]));
    CAPTURE(text(want[i]));
    CHECK(close(got[i], want[i]));
  }
}

// A placement, as a Transform element's attributes and as a matrix.
struct Placement {
  SFVec3f translation, scale, axis;
  float angle = 0;
  Mat4 matrix() const {
    return Mat4::translation(translation) * Mat4::rotation({axis.x, axis.y, axis.z, angle}) *
           Mat4::scale(scale);
  }
  std::string open() const {
    return "<Transform translation='" + text(translation) + "' rotation='" + text(axis) + " " +
           std::to_string(angle) + "' scale='" + text(scale) + "'>";
  }
};

} // namespace pick_sensor_surface_test

using namespace pick_sensor_surface_test;

TEST_CASE("LinePickSensor crossings, normals and texture coordinates match the placed triangles") {
  std::mt19937 engine(5);
  const auto in = [&](float lo, float hi) {
    return std::uniform_real_distribution<float>(lo, hi)(engine);
  };
  const auto vec = [&](float lo, float hi) {
    const float x = in(lo, hi), y = in(lo, hi);
    return SFVec3f{x, y, in(lo, hi)};
  };
  const auto place = [&] {
    Placement p;
    p.translation = vec(-2, 2);
    p.scale = vec(0.5f, 2);
    p.axis = vec3::normalize(vec(0.1f, 1));
    p.angle = std::round(in(-3, 3) * 1000) / 1000;
    return p;
  };
  struct Hit {
    float distance;
    SFVec3f point, normal, texCoord;
  };
  int crossings = 0;
  for (int scene = 0; scene < 100; ++scene) {
    CAPTURE(scene);
    const bool authored = scene % 3 == 0; // per-vertex normals
    const int perPoint = scene % 2 ? 3 : 2; // texture coordinate components
    const Placement target = place(), sensor = place();
    const Mat4 out = target.matrix(), back = sensor.matrix().inverse();
    const SFVec3f from = vec(-4, 4), to = vec(-4, 4);
    const SFVec3f worldFrom = sensor.matrix().transformPoint(from);
    const SFVec3f worldTo = sensor.matrix().transformPoint(to);

    std::vector<Hit> want;
    std::string points, texCoords, normals, index;
    for (int t = 0; t < 12; ++t) {
      const std::array<SFVec3f, 3> p{vec(-3, 3), vec(-3, 3), vec(-3, 3)};
      std::array<SFVec3f, 3> uv{vec(0, 1), vec(0, 1), vec(0, 1)}, n;
      const SFVec3f flat = vec3::normalize(vec3::cross(vec3::sub(p[1], p[0]), vec3::sub(p[2], p[0])));
      for (int k = 0; k < 3; ++k) {
        if (perPoint == 2) uv[k].z = 0;
        n[k] = authored ? vec3::normalize(vec3::add(flat, vec(-0.5f, 0.5f))) : flat;
        points += text(p[k]) + " ";
        texCoords += std::to_string(uv[k].x) + " " + std::to_string(uv[k].y) + " " +
                     (perPoint == 3 ? std::to_string(uv[k].z) + " " : "");
        normals += text(n[k]) + " ";
        index += std::to_string(3 * t + k) + " ";
      }
      // Cramer's rule in world space: from + s (to - from) = a + u e1 + v e2.
      const SFVec3f a = out.transformPoint(p[0]);
      const SFVec3f e1 = vec3::sub(out.transformPoint(p[1]), a);
      const SFVec3f e2 = vec3::sub(out.transformPoint(p[2]), a);
      const SFVec3f way = vec3::sub(worldTo, worldFrom), r = vec3::sub(worldFrom, a);
      const SFVec3f face = vec3::cross(e1, e2);
      const float det = -vec3::dot(way, face);
      const float s = vec3::dot(r, face) / det;
      const float u = vec3::dot(way, vec3::cross(r, e2)) / -det;
      const float v = vec3::dot(way, vec3::cross(e1, r)) / -det;
      if (s < 0 || s > 1 || u < 0 || v < 0 || u + v > 1) continue;
      const auto mix = [&](const std::array<SFVec3f, 3> &q) {
        return vec3::add(vec3::scale(q[0], 1 - u - v),
                         vec3::add(vec3::scale(q[1], u), vec3::scale(q[2], v)));
      };
      // A normal keeps its two tangents: carry them, and cross them again.
      const SFVec3f local = vec3::normalize(mix(n));
      const SFVec3f t1 = vec3::normalize(vec3::cross(local, std::fabs(local.x) < 0.7f ? SFVec3f{1, 0, 0}
                                                                                : SFVec3f{0, 1, 0}));
      const SFVec3f t2 = vec3::cross(local, t1);
      const Mat4 toSensor = back * out;
      const SFVec3f normal = vec3::normalize(
          vec3::cross(toSensor.transformDirection(t1), toSensor.transformDirection(t2)));
      const SFVec3f world = vec3::add(worldFrom, vec3::scale(way, s));
      want.push_back({s, back.transformPoint(world), normal, mix(uv)});
    }
    std::sort(want.begin(), want.end(), [](const Hit &l, const Hit &r) { return l.distance < r.distance; });
    crossings += static_cast<int>(want.size());

    const std::string dimension = perPoint == 3 ? "TextureCoordinate3D" : "TextureCoordinate";
    PickScene w(target.open() + "<Shape DEF='T'><IndexedTriangleSet solid='false' normalPerVertex='" +
                (authored ? "true" : "false") + "' index='" + index + "'><Coordinate point='" + points +
                "'/>" + (authored ? "<Normal vector='" + normals + "'/>" : "") + "<" + dimension +
                " point='" + texCoords + "'/></IndexedTriangleSet></Shape></Transform>" + sensor.open() +
                "<LinePickSensor DEF='S' sortOrder='ALL' intersectionType='GEOMETRY'>" +
                segment(from, to) + "<Shape USE='T' containerField='pickTarget'/></LinePickSensor></Transform>");
    const LinePickSensor &s = w.sensor();
    CHECK(s.getIsActive() == !want.empty());
    REQUIRE(s.getPickedPoint().size() == want.size());
    REQUIRE(s.getPickedNormal().size() == want.size());
    REQUIRE(s.getPickedTextureCoordinate().size() == want.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
      CAPTURE(i);
      CHECK(close(s.getPickedPoint()[i], want[i].point, 2e-3f));
      CHECK(close(s.getPickedNormal()[i], want[i].normal, 2e-3f));
      CHECK(close(s.getPickedTextureCoordinate()[i], want[i].texCoord, 2e-3f));
    }
  }
  CHECK(crossings > 40);
}

TEST_CASE("a segment in a polygon's plane crosses its edges, or starts inside it") {
  // §38.4.1. An L of three unit squares, and a separate square to its right.
  const std::string shape =
      "<IndexedFaceSet solid='false' coordIndex='0 1 4 3 -1 1 2 5 4 -1 3 4 7 6 -1 8 9 10 11 -1'>"
      "<Coordinate point='0 0 0, 1 0 0, 2 0 0, 0 1 0, 1 1 0, 2 1 0, 0 2 0, 1 2 0, "
      "4 0 0, 5 0 0, 5 1 0, 4 1 0'/>"
      "<TextureCoordinate point='0 0, 1 0, 2 0, 0 1, 1 1, 2 1, 0 2, 1 2, 4 0, 5 0, 5 1, 4 1'/>"
      "</IndexedFaceSet>";
  struct Case {
    const char *name;
    SFVec3f a, b;
    std::vector<SFVec3f> points;
  };
  const std::vector<Case> cases{
      {"through every part", {-1, 0.5f, 0}, {6, 0.5f, 0},
       {{0, 0.5f, 0}, {2, 0.5f, 0}, {4, 0.5f, 0}, {5, 0.5f, 0}}},
      {"the same, backwards", {6, 0.5f, 0}, {-1, 0.5f, 0},
       {{5, 0.5f, 0}, {4, 0.5f, 0}, {2, 0.5f, 0}, {0, 0.5f, 0}}},
      {"from inside to outside", {0.5f, 0.25f, 0}, {3, 0.25f, 0}, {{2, 0.25f, 0}}},
      {"from outside to inside", {-1, 1.5f, 0}, {0.5f, 1.5f, 0}, {{0, 1.5f, 0}}},
      {"wholly inside", {0.25f, 0.5f, 0}, {1.75f, 0.5f, 0}, {{0.25f, 0.5f, 0}}},
      {"slanted, over the inner corner", {-0.5f, 2, 0}, {2, -0.5f, 0}, {{0, 1.5f, 0}, {1.5f, 0, 0}}},
      {"beside the polygon", {3, -1, 0}, {3, 3, 0}, {}},
      {"in the notch of the L", {1.25f, 1.75f, 0}, {1.75f, 1.25f, 0}, {}},
      {"in a parallel plane", {-1, 0.5f, 0.01f}, {6, 0.5f, 0.01f}, {}},
      {"through the plane", {0.5f, 0.5f, -1}, {0.5f, 0.5f, 1}, {{0.5f, 0.5f, 0}}}};
  for (const Case &c : cases) {
    CAPTURE(c.name);
    PickScene w(linePick(c.a, c.b, shape));
    const LinePickSensor &s = w.sensor();
    checkPoints(s.getPickedPoint(), c.points);
    // The texture coordinates here equal the positions.
    checkPoints(s.getPickedTextureCoordinate(), c.points);
    checkPoints(s.getPickedNormal(), std::vector<SFVec3f>(c.points.size(), {0, 0, 1}));
  }
}

TEST_CASE("a BOUNDS crossing has the normal of the box face the segment enters") {
  const auto normalOf = [](const std::string &geometry, const SFVec3f &a, const SFVec3f &b) {
    PickScene w(linePick(a, b, geometry, "BOUNDS"));
    REQUIRE(w.sensor().getPickedNormal().size() == 1);
    return w.sensor().getPickedNormal()[0];
  };
  // A box from (1, 2, 3) to (3, 8, 13): off the origin, no two sides alike.
  const std::string box = "<IndexedLineSet coordIndex='0 1 -1'>"
                          "<Coordinate point='1 2 3, 3 8 13'/></IndexedLineSet>";
  const SFVec3f middle{2, 5, 8}, half{1, 3, 5};
  for (int axis = 0; axis < 3; ++axis)
    for (const float side : {1.0f, -1.0f}) {
      CAPTURE(axis);
      CAPTURE(side);
      const SFVec3f n{axis == 0 ? side : 0, axis == 1 ? side : 0, axis == 2 ? side : 0};
      // Near a corner of the face, coming in at a slant.
      const SFVec3f at{middle.x + half.x * (axis == 0 ? side : 0.8f),
                       middle.y + half.y * (axis == 1 ? side : -0.8f),
                       middle.z + half.z * (axis == 2 ? side : 0.8f)};
      const SFVec3f start = vec3::add(at, vec3::add(vec3::scale(n, 2), {0.1f, 0.1f, 0.1f}));
      const SFVec3f end = vec3::add(at, vec3::scale(vec3::sub(at, start), 0.4f));
      CHECK(close(normalOf(box, start, end), n));
    }
  // A flat target has two faces in one place.
  const std::string sheet = "<Rectangle2D size='4 4' solid='false'/>";
  CHECK(close(normalOf(sheet, {1.5f, 0.5f, 1}, {1.5f, 0.5f, -1}), {0, 0, 1}));
  CHECK(close(normalOf(sheet, {0.5f, -1.5f, -1}, {0.5f, -1.5f, 1}), {0, 0, -1}));
  CHECK(close(normalOf(sheet, {-5, 0.5f, 0}, {5, 0.5f, 0}), {-1, 0, 0})); // in its plane
}

TEST_CASE("pick sensors tell touching from apart at a millimetre") {
  // Two balls of a millimetre, 2.2 mm apart along a slant, then 1.8 mm.
  const auto scene = [](const std::string &sensor, const std::string &picking, float gap) {
    const SFVec3f at = vec3::scale(vec3::normalize({1, 2, -1}), gap);
    return "<Transform DEF='Ball' translation='" + text(at) +
           "'><Shape><Sphere radius='0.001'/></Shape></Transform><" + sensor +
           " DEF='S' intersectionType='GEOMETRY'>" + picking +
           "<Transform USE='Ball' containerField='pickTarget'/></" + sensor + ">";
  };
  const std::string ball = "<Sphere containerField='pickingGeometry' radius='0.001'/>";
  CHECK_FALSE(PickScene(scene("PrimitivePickSensor", ball, 0.0022f))
                  .sensor<PrimitivePickSensor>().getIsActive());
  CHECK(PickScene(scene("PrimitivePickSensor", ball, 0.0018f))
            .sensor<PrimitivePickSensor>().getIsActive());
  const std::string point = "<PointSet containerField='pickingGeometry'>"
                            "<Coordinate point='0 0 0'/></PointSet>";
  CHECK_FALSE(PickScene(scene("PointPickSensor", point, 0.0011f))
                  .sensor<PointPickSensor>().getIsActive());
  CHECK(PickScene(scene("PointPickSensor", point, 0.0009f)).sensor<PointPickSensor>().getIsActive());
}

TEST_CASE("a PickableGroup holds for its own subtree and not for the shapes after it") {
  const std::string body =
      "<Group DEF='All'><PickableGroup objectType='\"WALL\"'><Shape><Box DEF='Wall'/></Shape>"
      "<PickableGroup objectType='\"DOOR\"'><Shape><Box DEF='Door'/></Shape></PickableGroup>"
      "<Shape><Box DEF='Window'/></Shape></PickableGroup><Shape><Box DEF='Loose'/></Shape></Group>";
  const auto picked = [&](const std::string &want, const std::string &target) {
    PickScene w(body + "<LinePickSensor DEF='S' sortOrder='ALL' objectType='\"" + want + "\"'>" +
                segment({-5, 0, 0}, {5, 0, 0}) + target + "</LinePickSensor>");
    std::vector<std::string> names;
    for (const auto &g : w.sensor().getPickedGeometry())
      for (const char *name : {"Wall", "Door", "Window", "Loose"})
        if (w.def(name) == g.get()) names.push_back(name);
    return names;
  };
  const std::string all = "<Group USE='All' containerField='pickTarget'/>";
  CHECK(picked("WALL", all) == std::vector<std::string>{"Wall", "Window", "Loose"});
  CHECK(picked("DOOR", all) == std::vector<std::string>{"Loose"});
  // A shape named alone keeps the groups above it, and none beside it.
  const auto alone = [](const std::string &name) {
    return "<Shape containerField='pickTarget'><Box USE='" + name + "'/></Shape>";
  };
  CHECK(picked("DOOR", alone("Loose")) == std::vector<std::string>{"Loose"});
}

TEST_CASE("a disabled pick sensor turns inactive and picks again when enabled") {
  PickScene w(linePick({-5, 0, 0}, {5, 0, 0}, "<Box/>"));
  LinePickSensor &s = w.sensor();
  REQUIRE(s.getIsActive());
  s.setEnabled(false);
  w.ctx.tick(2.0);
  CHECK_FALSE(s.getIsActive());
  s.setEnabled(true);
  w.ctx.tick(3.0);
  CHECK(s.getIsActive());
}
