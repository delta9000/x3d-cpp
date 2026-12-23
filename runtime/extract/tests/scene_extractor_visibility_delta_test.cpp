// optional origin-distance hints must travel through advertised channels.
#include "SceneExtractor.hpp"
#include "Visibility.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"
#include "doctest/doctest.h"

#include <algorithm>
#include <any>
#include <cmath>
#include <map>
#include <memory>
#include <vector>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;
using namespace x3d::runtime::extract;

namespace {
using Node = std::shared_ptr<X3DNode>;
void set(const Node &node, const char *name, const std::any &value) {
  for (const auto &field : node->fields())
    if (field.x3dName == name && field.set) {
      field.set(*node, value);
      return;
    }
  FAIL("missing initialization field");
}
Node shape(const Node &geometry = createX3DNode("Box")) {
  auto node = createX3DNode("Shape");
  set(node, "geometry", geometry);
  return node;
}
Node frame(std::vector<Node> children, SFVec3f translation = {}) {
  auto node = createX3DNode("Transform");
  set(node, "children", std::move(children));
  set(node, "translation", translation);
  return node;
}
Node viewpoint(float far = 20) {
  auto node = createX3DNode("Viewpoint");
  set(node, "position", SFVec3f{0, 0, 10});
  set(node, "farDistance", far);
  return node;
}
struct Fixture {
  Scene scene;
  X3DExecutionContext ctx;
  MeshBuildOptions options;
  SceneExtractor ex;
  std::map<RenderItemId, RenderItem> mirror;
  explicit Fixture(std::vector<Node> roots, MeshBuildOptions opts = {})
      : options(std::move(opts)), ex(ctx, scene, options) {
    scene.rootNodes = std::move(roots);
    ctx.buildSceneGraph(scene);
    apply(ex.fullSnapshot());
  }
  void apply(const RenderDelta &delta) {
    for (auto id : delta.removed) REQUIRE(mirror.erase(id) == 1);
    for (auto id : delta.added) REQUIRE(mirror.emplace(id, ex.item(id)).second);
    // Copy only each advertised channel. A complete-record copy on an update
    // would conceal the stale host hint even if the extractor changed it.
    for (auto id : delta.updatedTransform) mirror.at(id).worldTransform = ex.item(id).worldTransform;
    for (auto id : delta.updatedGeometry) {
      mirror.at(id).geometry = ex.item(id).geometry;
      mirror.at(id).mesh = ex.item(id).mesh;
      mirror.at(id).geometry_ext = ex.item(id).geometry_ext;
    }
    for (auto id : delta.updatedMaterial) mirror.at(id).material = ex.item(id).material;
    SceneExtractor oracle(ctx, scene, options);
    auto snapshot = oracle.fullSnapshot();
    REQUIRE(snapshot.added.size() == mirror.size());
    for (auto id : snapshot.added) {
      const auto &expected = oracle.item(id);
      const auto found = std::find_if(mirror.begin(), mirror.end(), [&](const auto &item) {
        return item.second.path == expected.path;
      });
      REQUIRE(found != mirror.end());
      CHECK(found->second.beyondVisibilityLimit == expected.beyondVisibilityLimit);
    }
  }
  RenderDelta tick() {
    ctx.tick(1.0); // repeated timestamps: generation, not wall time, is the guard
    auto delta = ex.delta();
    apply(delta);
    if (!delta.removed.empty() && !delta.added.empty()) {
      // Every crossing settles: consuming an unchanged following tick must not
      // repeatedly replace the new baseline, for AoS and packed items alike.
      ctx.tick(1.0);
      const auto stable = ex.delta();
      CHECK(stable.removed.empty());
      CHECK(stable.added.empty());
      apply(stable);
    }
    return delta;
  }
  RenderDelta event(const Node &node, const char *field, std::any value) {
    ctx.postEvent(node.get(), field, std::move(value));
    return tick();
  }
  const RenderItem &under(const Node &ancestor) const {
    for (const auto &[id, item] : mirror) {
      (void)id;
      if (std::find(item.path.begin(), item.path.end(), ancestor.get()) != item.path.end())
        return item;
    }
    FAIL("missing placement");
    return mirror.begin()->second;
  }
};
// Scalar reference. Recompute the padded intervals from vertices on each call.
Aabb referenceBounds(const Aabb &box, const Mat4 &model) {
  const float lo[]{box.min.x, box.min.y, box.min.z, 1};
  const float hi[]{box.max.x, box.max.y, box.max.z, 1};
  float lower[3], upper[3];
  for (int row = 0; row < 3; ++row) {
    double a = 0, b = 0, scale = 0;
    for (int col = 0; col < 4; ++col) {
      const double m = model.m[4 * col + row];
      a += m * (m < 0 ? hi[col] : lo[col]);
      b += m * (m < 0 ? lo[col] : hi[col]);
      scale += std::abs(m) * std::max(std::abs(lo[col]), std::abs(hi[col]));
    }
    if (!(scale < std::numeric_limits<float>::max() / 4)) return {};
    const double pad = 32 * std::numeric_limits<float>::epsilon() * scale;
    lower[row] = static_cast<float>(a - pad);
    upper[row] = static_cast<float>(b + pad);
  }
  return {{lower[0], lower[1], lower[2]}, {upper[0], upper[1], upper[2]}, false};
}

void replacement(const RenderDelta &delta, std::size_t count) {
  CHECK(delta.removed.size() == count);
  CHECK(delta.added.size() == count);
  CHECK(delta.updatedTransform.empty());
  CHECK(delta.updatedGeometry.empty());
  CHECK(delta.updatedMaterial.empty());
}
void retained(const RenderDelta &delta) {
  CHECK(delta.removed.empty());
  CHECK(delta.added.empty());
}
} // namespace

TEST_CASE("visibility hint delta: farDistance precedence fallback and disabled limits") {
  auto vp = viewpoint();
  auto nav = createX3DNode("NavigationInfo");
  set(nav, "visibilityLimit", 4.0f);
  auto box = shape();
  Fixture f({vp, nav, box});
  CHECK_FALSE(f.under(box).beyondVisibilityLimit); // origin distance 10 < far 20
  replacement(f.event(vp, "farDistance", 5.0f), 1);
  CHECK(f.under(box).beyondVisibilityLimit);
  auto mesh = f.under(box).mesh;
  retained(f.event(nav, "visibilityLimit", 100.0f)); // farDistance wins
  CHECK(f.under(box).beyondVisibilityLimit);
  CHECK(f.under(box).mesh == mesh);
  replacement(f.event(vp, "farDistance", -1.0f), 1); // fallback to nav 100
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  replacement(f.event(nav, "visibilityLimit", 5.0f), 1);
  CHECK(f.under(box).beyondVisibilityLimit);
  replacement(f.event(nav, "visibilityLimit", 0.0f), 1); // finite -> unlimited
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  retained(f.event(vp, "farDistance", 10.0f)); // equality is not beyond
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  replacement(f.event(vp, "farDistance", 9.0f), 1);
  CHECK(f.under(box).beyondVisibilityLimit);
  replacement(f.event(vp, "farDistance", 10.0f), 1);
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  retained(f.ex.delta()); // same generation stays empty
}

TEST_CASE("visibility hint delta: a Viewpoint parent scale changes the world range") {
  auto vp = viewpoint(-1);
  set(vp, "position", SFVec3f{0, 0, 0});
  auto vpFrame = frame({vp});
  set(vpFrame, "scale", SFVec3f{2, 2, 2});
  auto nav = createX3DNode("NavigationInfo");
  set(nav, "visibilityLimit", 4.0f);
  const auto near = frame({shape()}, {0, 0, -6});
  const auto far = frame({shape()}, {0, 0, -10});
  Fixture f({vpFrame, nav, near, far});
  CHECK_FALSE(f.under(near).beyondVisibilityLimit);
  CHECK(f.under(far).beyondVisibilityLimit);
  CHECK(f.ex.camera().farPlane == doctest::Approx(4));
  replacement(f.event(vpFrame, "scale", SFVec3f{1, 1, 1}), 2);
  CHECK(f.under(near).beyondVisibilityLimit);
  replacement(f.event(vpFrame, "scale", SFVec3f{3, 3, 3}), 2);
  CHECK_FALSE(f.under(near).beyondVisibilityLimit);
  CHECK_FALSE(f.under(far).beyondVisibilityLimit);
  retained(f.event(vpFrame, "scale", SFVec3f{4, 4, 4}));
  replacement(f.event(vp, "farDistance", 2.0f), 2);
  CHECK_FALSE(f.under(near).beyondVisibilityLimit);
  CHECK(f.under(far).beyondVisibilityLimit);
  CHECK(f.ex.camera().farPlane == doctest::Approx(2));
}

TEST_CASE("visibility hint delta: binding changes re-evaluate effective limits") {
  auto vp = viewpoint(-1);
  auto close = viewpoint(5);
  auto nav = createX3DNode("NavigationInfo");
  auto otherNav = createX3DNode("NavigationInfo");
  set(nav, "visibilityLimit", 20.0f);
  set(otherNav, "visibilityLimit", 5.0f);
  auto box = shape();
  Fixture f({vp, close, nav, otherNav, box});
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  replacement(f.event(otherNav, "set_bind", true), 1);
  CHECK(f.under(box).beyondVisibilityLimit);
  replacement(f.event(nav, "set_bind", true), 1);
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  replacement(f.event(close, "set_bind", true), 1);
  CHECK(f.under(box).beyondVisibilityLimit);
  replacement(f.event(vp, "set_bind", true), 1);
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
}

TEST_CASE("visibility hint delta: per-placement ancestor translation scale and rotation") {
  auto shared = shape();
  auto child = frame({shared}, {0, 0, 15});
  auto left = frame({child});
  auto right = frame({child});
  auto unrelated = frame({shape()});
  Fixture f({viewpoint(), left, right, unrelated});
  CHECK_FALSE(f.under(left).beyondVisibilityLimit); // distance 5
  auto mesh = f.under(unrelated).mesh;
  retained(f.event(left, "translation", SFVec3f{1, 0, 0})); // sqrt(26) < 20
  CHECK(f.under(unrelated).mesh == mesh);
  CHECK(f.under(left).mesh == f.under(right).mesh);
  replacement(f.event(left, "translation", SFVec3f{30, 0, 0}), 3);
  CHECK(f.under(left).beyondVisibilityLimit);
  CHECK_FALSE(f.under(right).beyondVisibilityLimit);
  replacement(f.event(left, "translation", SFVec3f{0, 0, 0}), 3);
  replacement(f.event(left, "scale", SFVec3f{3, 3, 3}), 3); // origin z45, distance35
  CHECK(f.under(left).beyondVisibilityLimit);
  replacement(f.event(left, "scale", SFVec3f{1, 1, 1}), 3);
  replacement(f.event(left, "rotation", SFRotation{0, 1, 0, 3.14159265f}), 3);
  CHECK(f.under(left).beyondVisibilityLimit); // origin z-15, distance25
  replacement(f.event(left, "rotation", SFRotation{0, 1, 0, 0}), 3);
  CHECK_FALSE(f.under(left).beyondVisibilityLimit);
}

TEST_CASE("visibility hint delta: tracked eye and viewpoint motion only replace at crossings") {
  auto vp = viewpoint();
  auto box = shape();
  Fixture f({vp, box});
  auto mesh = f.under(box).mesh;
  f.ctx.setHeadPose({1, 0, 0}, {0, 1, 0, 0});
  retained(f.tick());
  CHECK(f.under(box).mesh == mesh);
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  f.ctx.setHeadPose({30, 0, 0}, {0, 1, 0, 0});
  replacement(f.tick(), 1);
  CHECK(f.under(box).beyondVisibilityLimit);
  f.ctx.setHeadPose({0, 0, 0}, {0, 1, 0, 0});
  replacement(f.tick(), 1);
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  replacement(f.event(vp, "position", SFVec3f{0, 0, 30}), 1);
  CHECK(f.under(box).beyondVisibilityLimit);
  replacement(f.event(vp, "position", SFVec3f{0, 0, 10}), 1);
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
  mesh = f.under(box).mesh;
  for (int i = 0; i < 20; ++i) {
    f.ctx.setHeadPose({float(i % 2), 0, 0}, {0, 1, 0, 0});
    retained(f.tick());
    CHECK(f.under(box).mesh == mesh);
  }
}

TEST_CASE("visibility hint delta: unlimited scenes retain meshes during eye and TRS changes") {
  auto vp = viewpoint(-1);
  auto box = shape();
  auto parent = frame({box});
  Fixture f({vp, parent});
  auto mesh = f.under(box).mesh;
  for (int i = 0; i < 20; ++i) {
    f.ctx.setHeadPose({float(i * 100), 0, 0}, {0, 1, 0, 0});
    retained(f.event(parent, "translation", SFVec3f{0, float(i * 100), 0}));
    CHECK_FALSE(f.under(box).beyondVisibilityLimit);
    CHECK(f.under(box).mesh == mesh);
  }
}

TEST_CASE("visibility hint delta: initial empty and dormant placements publish current hints on activation") {
  auto vp = viewpoint();
  auto coord = createX3DNode("Coordinate");
  auto geometry = createX3DNode("TriangleSet");
  set(geometry, "coord", coord);
  auto item = shape(geometry);
  auto parent = frame({item});
  auto unrelated = shape();
  Fixture f({vp, parent, unrelated});
  auto mesh = f.under(unrelated).mesh;
  retained(f.event(parent, "translation", SFVec3f{30, 0, 0}));
  const MFVec3f triangle{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  auto delta = f.event(coord, "point", triangle);
  CHECK(delta.added.size() == 1);
  CHECK(delta.removed.empty());
  CHECK(f.under(item).beyondVisibilityLimit);
  CHECK(f.under(unrelated).mesh == mesh);
  delta = f.event(coord, "point", MFVec3f{});
  CHECK(delta.removed.size() == 1);
  retained(f.event(parent, "translation", SFVec3f{0, 0, 0}));
  delta = f.event(coord, "point", triangle);
  CHECK(delta.added.size() == 1);
  CHECK(delta.removed.empty());
  CHECK_FALSE(f.under(item).beyondVisibilityLimit);
  CHECK((f.under(item).worldTransform.transformPoint({0, 0, 0}) == SFVec3f{0, 0, 0}));
  CHECK(f.under(unrelated).mesh == mesh);
  f.event(coord, "point", MFVec3f{});
  retained(f.event(vp, "farDistance", 12.0f)); // unrelated origin stays within limit
  retained(f.event(parent, "translation", SFVec3f{30, 0, 0}));
  delta = f.event(coord, "point", triangle);
  CHECK(delta.added.size() == 1);
  CHECK(f.under(item).beyondVisibilityLimit);
  CHECK(f.under(unrelated).mesh == mesh);
  f.event(coord, "point", MFVec3f{});
  retained(f.event(vp, "farDistance", 20.0f));
  f.ctx.setHeadPose({15, 0, 0}, {0, 1, 0, 0});
  retained(f.tick()); // both old live and future revived origins are <20 away
  delta = f.event(coord, "point", triangle);
  CHECK(delta.added.size() == 1);
  CHECK_FALSE(f.under(item).beyondVisibilityLimit);
  CHECK(f.under(unrelated).mesh == mesh);

}

TEST_CASE("visibility hint delta: packed geometry uses the same origin rule without repeated replacements") {
  MeshBuildOptions options;
  options.externalGeometryResolver = [](const ExternalGeometryRequest &) {
    PackedMesh mesh;
    VertexBufferView positions;
    positions.component_type = ComponentType::Float;
    positions.components_per_vertex = 3;
    positions.vertex_count = 3;
    mesh.set_attrib(VertexAttrib::Position, positions, std::vector<std::uint8_t>(36));
    mesh.vertex_count = 3;
    return mesh;
  };
  auto vp = viewpoint(5);
  auto packed = shape(createX3DNode("InlineGeometry"));
  Fixture f({vp, packed}, options);
  REQUIRE(f.mirror.size() == 1);
  CHECK(f.under(packed).geometry_ext.is_packed());
  CHECK(f.under(packed).beyondVisibilityLimit); // origin distance10 > 5
  for (int i = 0; i < 3; ++i) retained(f.tick());
  replacement(f.event(vp, "farDistance", 20.0f), 1);
  CHECK_FALSE(f.under(packed).beyondVisibilityLimit);
  for (int i = 0; i < 3; ++i) retained(f.tick());
}

TEST_CASE("visibility hint delta: Billboard crossings use current child origins") {
  auto box = shape();
  auto child = frame({box}, {10, 0, 0});
  auto billboard = createX3DNode("Billboard");
  set(billboard, "children", std::vector<Node>{child});
  Fixture f({viewpoint(25), billboard});
  CHECK_FALSE(f.under(box).beyondVisibilityLimit); // sqrt(200) < 25
  f.ctx.setHeadPose({30, 0, 0}, {0, 1, 0, 0});
  replacement(f.tick(), 1);
  // A stale (10,0,0) origin would be only sqrt(500) away and incorrectly false.
  // The facing frame moves it to (sqrt(10),0,-3*sqrt(10)); distance sqrt(1100).
  CHECK(f.under(box).beyondVisibilityLimit);
  CHECK(f.under(box).worldTransform.m[12] == doctest::Approx(std::sqrt(10.0f)));
  CHECK(f.under(box).worldTransform.m[14] == doctest::Approx(-3 * std::sqrt(10.0f)));
  replacement(f.event(billboard, "axisOfRotation", SFVec3f{1, 0, 0}), 1);
  CHECK_FALSE(f.under(box).beyondVisibilityLimit); // X-only rotation leaves origin (10,0,0)
  replacement(f.event(billboard, "axisOfRotation", SFVec3f{0, 1, 0}), 1);
  CHECK(f.under(box).beyondVisibilityLimit);
  f.ctx.setHeadPose({0, 0, 0}, {0, 1, 0, 0});
  replacement(f.tick(), 1);
  CHECK_FALSE(f.under(box).beyondVisibilityLimit);
}

TEST_CASE("placement visibility agrees with fresh bounds across sparse and skipped deltas") {
  auto coord = createX3DNode("Coordinate");
  auto geometry = createX3DNode("TriangleSet");
  set(geometry, "coord", coord);
  auto moving = frame({shape(geometry)});
  std::vector<Node> roots{moving};
  for (int i = -9; i <= 9; ++i) roots.push_back(frame({shape()}, {float(i), 0, 0}));
  Fixture f(std::move(roots));
  std::array<Mat4, 16> views;
  for (int i = 0; i < 16; ++i) views[i] = Mat4::translation({float(i - 8), 0, 0});
  views[0].m[12] = 2.000001f; // Inside the rounding allowance.
  auto check = [&] {
    for (bool gl : {false, true}) {
      std::vector<std::uint16_t> expected(f.ex.itemCount()), actual(expected.size(), 0xffff);
      for (const auto &[id, item] : f.mirror) {
        auto box = referenceBounds(MeshBounds::compute(*item.mesh), item.worldTransform);
        for (unsigned i = 0; i < views.size(); ++i)
          if (Frustum(views[i], 1, 1, gl).visible(box))
            expected[id] |= static_cast<std::uint16_t>(1u << i);
      }
      std::array<ViewVolume, 16> volumes;
      for (std::size_t i = 0; i < views.size(); ++i)
        volumes[i] = {views[i], gl ? ClipDepth::MinusOneToOne : ClipDepth::ZeroToOne, {}, {640, 480}};
      f.ex.visiblePlacements(volumes, actual);
      CHECK(actual == expected);
    }
  };
  check();
  const MFVec3f triangle{{0, 0, 0}, {1, 0, 0}, {0, 1, 0}};
  REQUIRE(f.event(coord, "point", triangle).added.size() == 1);
  check();
  REQUIRE(f.event(moving, "translation", SFVec3f{5, 0, 0}).updatedTransform.size() == 1);
  check();
  REQUIRE(f.event(coord, "point", MFVec3f{{-5, 0, 0}, {-4, 0, 0}, {-5, 1, 0}}).updatedGeometry.size() == 1);
  check();
  // Transform-only refresh must use the replacement mesh's local interval.
  REQUIRE(f.event(moving, "translation", SFVec3f{9, 0, 0}).updatedTransform.size() == 1);
  check();
  REQUIRE(f.event(coord, "point", MFVec3f{}).removed.size() == 1);
  check();
  f.event(coord, "point", triangle);
  f.event(moving, "translation", SFVec3f{-4, 0, 0});
  f.tick();
  check();
}

TEST_CASE("visiblePlacements: each view uses its own depth range and pixel size") {
  const auto points = createX3DNode("PointSet"), coord = createX3DNode("Coordinate");
  set(coord, "point", MFVec3f{{1.05f, 0, 0}});
  set(points, "coord", coord);
  Fixture f({shape(points), frame({shape()}, {0, 0, -1.5f})});
  RenderItemId point = 0, box = 0;
  for (const auto &[id, item] : f.mirror) (item.mesh->topology == Topology::Points ? point : box) = id;
  // Clip x is world x. Three pixels past the edge reach 1.05 at 40 wide, not at 4000.
  const std::array<ViewVolume, 4> views{{
      {Mat4::identity(), ClipDepth::MinusOneToOne, {}, {40, 40}},
      {Mat4::identity(), ClipDepth::MinusOneToOne, {}, {4000, 4000}},
      {Mat4::identity(), ClipDepth::ZeroToOne, {}, {40, 40}},
      {Mat4::identity(), ClipDepth::MinusOneToOne, {}, {}}}}; // unknown size: kept
  std::vector<std::uint16_t> masks(f.ex.itemCount());
  f.ex.visiblePlacements(views, masks);
  CHECK(masks[point] == 0b1101);
  CHECK(masks[box] == 0b1011); // z in [-2.5, -0.5] is outside 0..1
}

TEST_CASE("localBounds is the mesh's own box, shared by placements and refreshed on edits") {
  const auto geometry = createX3DNode("PointSet"), coord = createX3DNode("Coordinate");
  set(coord, "point", MFVec3f{{0, 0, 0}, {1, 2, 3}});
  set(geometry, "coord", coord);
  const auto shared = shape(geometry);
  Fixture f({frame({shared}, {5, 0, 0}), frame({shared}, {-5, 0, 0})});
  REQUIRE(f.mirror.size() == 2);
  for (const auto &[id, item] : f.mirror) {
    CHECK(f.ex.localBounds(id).min == SFVec3f{0, 0, 0});
    CHECK(f.ex.localBounds(id).max == SFVec3f{1, 2, 3});
  }
  CHECK(f.ex.sceneWorldBounds().max == SFVec3f{6, 2, 3});
  f.event(coord, "point", MFVec3f{{0, 0, 0}, {4, 2, 3}});
  for (const auto &[id, item] : f.mirror) CHECK(f.ex.localBounds(id).max == SFVec3f{4, 2, 3});
}

// Head motion retests only the items the eye could have carried across the
// limit. The oracle in Fixture::apply checks every hint after every step.
TEST_CASE("visibility hint delta: small head motion, moving items and new items agree with a full test") {
  auto vp = viewpoint(-1);
  set(vp, "position", SFVec3f{0, 0, 0});
  auto nav = createX3DNode("NavigationInfo");
  set(nav, "visibilityLimit", 20.0f);
  std::vector<Node> roots{vp, nav};
  for (int i = 0; i < 40; ++i) // one every 0.73 m, on both sides of the limit
    roots.push_back(frame({shape()}, {static_cast<float>(i % 3), 0, -5.0f - 0.73f * i}));
  auto mover = frame({shape()}, {0, 0, -3});
  auto late = createX3DNode("Switch");
  set(late, "children", std::vector<Node>{frame({shape()}, {0, 0, -40})});
  roots.push_back(mover);
  roots.push_back(late);
  Fixture f(roots);
  float z = 0;
  const auto move = [&](float to) { f.event(vp, "position", SFVec3f{0, 0, z = to}); };
  for (int i = 0; i < 60; ++i) move(-0.037f * i);
  for (int i = 0; i < 60; ++i) move(z + 0.051f);
  move(-9);
  move(-9.01f);
  // An object that moves while the eye is still, then carries on moving.
  for (int i = 0; i < 12; ++i)
    f.event(mover, "translation", SFVec3f{0, 0, -3.0f - 3.0f * i});
  for (int i = 0; i < 30; ++i) {
    f.ctx.postEvent(mover.get(), "translation", std::any(SFVec3f{0, 0, -28.9f - 0.02f * i}));
    move(z - 0.013f);
  }
  f.event(late, "whichChoice", SFInt32{0});
  for (int i = 0; i < 150; ++i) move(z - 0.11f);
  f.event(nav, "visibilityLimit", 8.0f);
  for (int i = 0; i < 80; ++i) move(z + 0.17f);
}

TEST_CASE("visibility hint delta: Layout edits and surface sizes move the items they place") {
  // §36: the frame follows fields and the surface, not a Transform.
  auto vp = viewpoint(1.05f);
  set(vp, "nearDistance", 1.0f);
  auto layout = createX3DNode("Layout");
  set(layout, "size", MFFloat{0.1f, 0.1f});
  auto group = createX3DNode("LayoutGroup");
  set(group, "layout", layout);
  set(group, "children", std::vector<Node>{shape()});
  Fixture f({vp, group});
  f.ctx.setSurface({600, 600});
  f.tick();
  CHECK_FALSE(f.under(group).beyondVisibilityLimit);
  f.event(layout, "offset", MFFloat{0.5f, 0});
  CHECK(f.under(group).beyondVisibilityLimit);
  f.event(layout, "offset", MFFloat{0.2f, 0});
  CHECK_FALSE(f.under(group).beyondVisibilityLimit);
  f.ctx.setSurface({1200, 600}); // twice as wide, so twice as far to the side
  f.tick();
  CHECK(f.under(group).beyondVisibilityLimit);
}
