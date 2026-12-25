#include "view_dependent_test_detail.hpp"

#include "LayoutFrames.hpp"
#include "SceneExtractor.hpp"
#include "ViewDependentSystem.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"

#include <array>
#include <limits>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::setF;
using x3d::test::view_dependent_detail::getF;

TEST_SUITE_BEGIN("view_dependent_visibility");

TEST_CASE("view dependent: fallback visibility expands only the longer viewport axis") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 10}));
  setF(vp, "fieldOfView", std::any(1.5707963f));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);

  // At depth 10 the 90-degree field spans +/-10 on the short axis and +/-20 on the long one.
  ctx.setSurface({1200, 600});
  setF(vs, "center", std::any(SFVec3f{19, 0, 0}));
  ctx.tick(1);
  CHECK(getF<bool>(vs, "isActive"));
  ctx.setSurface({600, 1200});
  ctx.tick(2);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
  setF(vs, "center", std::any(SFVec3f{0, 19, 0}));
  ctx.tick(3);
  CHECK(getF<bool>(vs, "isActive"));
  ctx.setSurface({1200, 600});
  ctx.tick(4);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
}

// X3D 4.1 §22.3.1: a size of -1 -1 -1 is unbounded.
TEST_CASE("view dependent: an unbounded visibility sensor is visible from anywhere") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{-1, -1, -1}));
  setF(vs, "center", std::any(SFVec3f{0, 0, 50})); // behind the camera
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  ctx.tick(1);
  CHECK(getF<bool>(vs, "isActive"));
  setF(vs, "enabled", std::any(false));
  ctx.tick(2);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
}

// §22.4.3 has no zero volume rule: a rectangle, a line or a point can be in view.
TEST_CASE("view dependent: a flat visibility sensor is visible while it is in view") {
  SFVec3f size{};
  SUBCASE("rectangle") { size = {2, 2, 0}; }
  SUBCASE("rectangle seen edge on") { size = {0, 2, 2}; }
  SUBCASE("line") { size = {0, 2, 0}; }
  SUBCASE("point") { size = {0, 0, 0}; }
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(size));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  SUBCASE("default volume") {}
  SUBCASE("host view volume") {
    // Sees x and y from -1 to 1 and z from -1 to 1.
    REQUIRE(ctx.setViewVolumes(std::array{Mat4::identity()}));
  }
  ctx.tick(1);
  CHECK(getF<bool>(vs, "isActive"));
  CHECK(getF<SFTime>(vs, "enterTime") == 1.0);
  setF(vs, "center", std::any(SFVec3f{0, 0, 50})); // behind the camera
  ctx.tick(2);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
  CHECK(getF<SFTime>(vs, "exitTime") == 2.0);
}

TEST_CASE("view dependent: a negative size component hides a visibility sensor") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{2, 2, 2}));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  ctx.tick(1);
  REQUIRE(getF<bool>(vs, "isActive"));
  setF(vs, "size", std::any(SFVec3f{2, -2, 2}));
  ctx.tick(2);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
}

TEST_CASE("view dependent: empty view volumes preserve visibility events") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{2, 2, 2}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 10}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);

  SUBCASE("default volumes") {}
  SUBCASE("explicitly cleared volumes") {
    const std::array volumes{Mat4::translation({-10, 0, 0})};
    REQUIRE(ctx.setViewVolumes(volumes));
    REQUIRE(ctx.setViewVolumes({}));
  }
  ctx.tick(1.0);
  CHECK(getF<bool>(vs, "isActive"));
  CHECK(getF<SFTime>(vs, "enterTime") == 1.0);
  CHECK(getF<SFTime>(vs, "exitTime") == -1.0);
  setF(vs, "center", std::any(SFVec3f{0, 0, 50})); // behind the camera
  ctx.tick(2.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
  CHECK(getF<SFTime>(vs, "enterTime") == 1.0);
  CHECK(getF<SFTime>(vs, "exitTime") == 2.0);
}

TEST_CASE("off-axis reverse Z clips finite far and keeps infinite far") {
  auto sensor = createX3DNode("VisibilitySensor");
  setF(sensor, "size", std::any(SFVec3f{0.1f,0.1f,0.1f}));
  setF(sensor, "center", std::any(SFVec3f{15,0,-12}));
  Scene scene;
  scene.addRootNode(sensor);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  Mat4 p{{1,0,0,0, 0,1,0,0, 0.5f,0,0.125f,-1, 0,0,1.125f,0}};
  REQUIRE(ctx.setViewVolumes(std::array{p}));
  ctx.tick(1);
  CHECK(getF<bool>(sensor, "isActive"));
  REQUIRE(ctx.setViewVolumes(std::array{p}, {}, ClipDepth::ZeroToOne));
  ctx.tick(2);
  CHECK_FALSE(getF<bool>(sensor, "isActive"));
  p.m[10] = 0;
  p.m[14] = 1;
  REQUIRE(ctx.setViewVolumes(std::array{p}, {}, ClipDepth::ZeroToOne));
  ctx.tick(3);
  CHECK(getF<bool>(sensor, "isActive"));
}

static Mat4 visibilityProjection(float left, float right, float bottom, float top) {
  // Perspective bounds at the near plane. Clip depth is -w to +w.
  constexpr float near = 1.0f, far = 20.0f;
  return Mat4{{2 * near / (right - left), 0, 0, 0,
               0, 2 * near / (top - bottom), 0, 0,
               (right + left) / (right - left), (top + bottom) / (top - bottom),
               -(far + near) / (far - near), -1,
               0, 0, -2 * far * near / (far - near), 0}};
}

TEST_CASE("view dependent: visibility uses either off-axis CAVE wall") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
  // In front of the left wall's camera and behind the front wall's camera.
  auto placement = createX3DNode("Transform");
  setF(placement, "translation", std::any(SFVec3f{-4, 0, 1}));
  setF(placement, "children", std::any(MFNode{vs}));
  Scene scene; scene.addRootNode(placement);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  constexpr float quarterTurn = 1.57079632679f;
  const Mat4 leftWall = visibilityProjection(-0.8f, 0.4f, -0.5f, 0.7f) *
                        Mat4::rotation({0, 1, 0, -quarterTurn});
  const Mat4 frontWall = visibilityProjection(-0.4f, 0.8f, -0.5f, 0.7f);
  const std::array both{frontWall, leftWall};
  const std::array frontOnly{frontWall};
  REQUIRE(ctx.setViewVolumes(both));
  ctx.tick(1.0);
  CHECK(getF<bool>(vs, "isActive"));
  REQUIRE(ctx.setViewVolumes(frontOnly));
  ctx.tick(2.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
}

TEST_CASE("view dependent: visibility at the edge of one stereo eye") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.01f, 0.01f, 0.01f}));
  setF(vs, "center", std::any(SFVec3f{2.02f, 0, -2}));
  Scene scene; scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  const Mat4 projection = visibilityProjection(-1, 1, -1, 1);
  constexpr float halfEyeSpacing = 0.065f / 2;
  const Mat4 leftEye = projection * Mat4::translation({halfEyeSpacing, 0, 0});
  const Mat4 rightEye = projection * Mat4::translation({-halfEyeSpacing, 0, 0});
  const std::array leftOnly{leftEye};
  const std::array rightOnly{rightEye};
  const std::array both{leftEye, rightEye};
  REQUIRE(ctx.setViewVolumes(leftOnly));
  ctx.tick(1.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
  REQUIRE(ctx.setViewVolumes(rightOnly));
  ctx.tick(2.0);
  CHECK(getF<bool>(vs, "isActive"));
  REQUIRE(ctx.setViewVolumes(both));
  ctx.tick(3.0);
  CHECK(getF<bool>(vs, "isActive"));
}

TEST_CASE("view dependent: visibility volume inputs are bounded and finite") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
  Scene scene; scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);

  Mat4 nan = Mat4::identity();
  nan.m[12] = std::numeric_limits<float>::quiet_NaN();
  Mat4 infinity = Mat4::identity();
  infinity.m[15] = std::numeric_limits<float>::infinity();
  const Mat4 away = Mat4::translation({-10, 0, 0});
  const std::array mixed{nan, away, infinity};
  REQUIRE(ctx.setViewVolumes(mixed));
  ctx.tick(1.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));

  std::array<Mat4, 16> maxVolumes;
  maxVolumes.fill(away);
  maxVolumes.back() = Mat4::identity();
  REQUIRE(ctx.setViewVolumes(maxVolumes));
  ctx.tick(2.0);
  CHECK(getF<bool>(vs, "isActive"));

  std::array<Mat4, 17> tooMany;
  tooMany.fill(away);
  CHECK_FALSE(ctx.setViewVolumes(tooMany));
  ctx.tick(3.0);
  CHECK(getF<bool>(vs, "isActive"));

  const std::array invalidOnly{nan, infinity};
  setF(vs, "center", std::any(SFVec3f{0, 0, -10}));
  REQUIRE(ctx.setViewVolumes(invalidOnly));
  ctx.tick(4.0);
  CHECK(getF<bool>(vs, "isActive")); // no usable host volumes, so use the viewpoint
}

TEST_CASE("view dependent: visible false skip") {
  auto grp = createX3DNode("Group");
  setF(grp, "visible", std::any(false)); // X3D 4.0: not displayed
  auto shape = createX3DNode("Shape"); auto box = createX3DNode("Box");
  setF(shape, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  for (auto &f : grp->fields()) if (f.x3dName=="children"&&f.set)
    f.set(*grp, std::any(std::vector<std::shared_ptr<X3DNode>>{shape}));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(grp);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((snap.added.empty())); // visible=FALSE subtree produces no render items
}

TEST_CASE("view dependent: visibility limit tag") {
  auto nav = createX3DNode("NavigationInfo");
  setF(nav, "visibilityLimit", std::any(SFFloat(5.0f)));
  auto shape = createX3DNode("Shape"); auto box = createX3DNode("Box");
  setF(shape, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  auto tf = createX3DNode("Transform");
  setF(tf, "translation", std::any(SFVec3f{0, 0, -100})); // far from viewer
  for (auto &f : tf->fields()) if (f.x3dName=="children"&&f.set)
    f.set(*tf, std::any(std::vector<std::shared_ptr<X3DNode>>{shape}));
  auto vp = createX3DNode("Viewpoint"); setF(vp,"position",std::any(SFVec3f{0,0,0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(nav); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((!snap.added.empty()));
  CHECK((ex.item(snap.added[0]).beyondVisibilityLimit)); // >5 units away -> tagged
}

// A wider horizontal projection includes the right box and excludes the upper box.
TEST_CASE("view dependent: visibility frustum per axis") {
  auto mkSensor = [](float x, float y) {
    auto vs = createX3DNode("VisibilitySensor");
    setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
    setF(vs, "center", std::any(SFVec3f{x, y, 0}));
    return vs;
  };
  auto right = mkSensor(6, 0);
  auto up = mkSensor(0, 6);
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 10}));
  setF(vp, "fieldOfView", std::any(SFFloat(0.7854f)));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(right); scene.addRootNode(up);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(right.get(), ctx); vds->attach(up.get(), ctx); ctx.addSystem(vds);
  bool rightActive = false, upActive = false;
  vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==right.get()) rightActive=a; if (n==up.get()) upActive=a; });
  const std::array volumes{visibilityProjection(-0.8f, 0.8f, -0.4f, 0.4f) *
                           Mat4::translation({0, 0, -10})};
  REQUIRE(ctx.setViewVolumes(volumes));
  ctx.tick(0.0);
  CHECK((rightActive));   // ~31deg horizontal off-axis, inside the widened horizontal angle (~40deg)
  CHECK((!upActive));     // ~31deg vertical off-axis, still outside the 22.5deg vertical angle
}

TEST_CASE("view dependent: visibility volume tests near and far planes") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{0.2f, 0.2f, 0.2f}));
  Scene scene; scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  const std::array volumes{visibilityProjection(-1, 1, -1, 1)};
  REQUIRE(ctx.setViewVolumes(volumes));

  setF(vs, "center", std::any(SFVec3f{0, 0, -0.5f}));
  ctx.tick(1.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
  setF(vs, "center", std::any(SFVec3f{0, 0, -0.95f})); // straddles the near plane
  ctx.tick(2.0);
  CHECK(getF<bool>(vs, "isActive"));
  setF(vs, "center", std::any(SFVec3f{0, 0, -21}));
  ctx.tick(3.0);
  CHECK_FALSE(getF<bool>(vs, "isActive"));
}

// Visibility uses world extent, including ancestor scale.
// A large local box under a small scale has a small world extent and is culled.
TEST_CASE("view dependent: visibility world extent scale") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{10, 10, 10}));   // local (big)...
  setF(vs, "center", std::any(SFVec3f{0, 0, 0}));
  auto tf = createX3DNode("Transform");
  setF(tf, "translation", std::any(SFVec3f{6, 0, 0}));
  setF(tf, "scale", std::any(SFVec3f{0.01f, 0.01f, 0.01f}));
  for (auto &f : tf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*tf, std::any(std::vector<std::shared_ptr<X3DNode>>{vs}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 10}));
  setF(vp, "fieldOfView", std::any(SFFloat(0.7854f)));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(vs.get(), ctx); ctx.addSystem(vds);
  bool active = false; vds->setSensorHook([&](X3DNode *n, bool a, double){ if (n==vs.get()) active=a; });
  ctx.tick(0.0);
  CHECK((!active)); // world box is 0.1 wide at x=6 -> outside the 22.5deg frustum
}

TEST_CASE("disabling_visibility_sensor_sends_exit_time") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{4, 4, 4}));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(vs);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(vs.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  REQUIRE(getF<SFBool>(vs, "isActive"));
  setF(vs, "enabled", std::any(SFBool{false}));
  ctx.tick(1.0);
  CHECK_FALSE(getF<SFBool>(vs, "isActive"));
  CHECK(getF<SFTime>(vs, "exitTime") == 1.0);
}

TEST_CASE("visibility_sensor_uses_union_of_active_instances") {
  auto vs = createX3DNode("VisibilitySensor");
  setF(vs, "size", std::any(SFVec3f{4, 4, 4}));
  auto far = createX3DNode("Transform");
  auto near = createX3DNode("Transform");
  setF(far, "translation", std::any(SFVec3f{100, 0, 0}));
  setF(far, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{vs}));
  setF(near, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{vs}));
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{100.0f}));
  setF(lod, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{near, createX3DNode("Shape")}));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod); scene.addRootNode(far);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(vs.get(), ctx); ctx.addSystem(vds);
  bool active = false;
  vds->setSensorHook([&](X3DNode *n, bool a, double) {
    if (n == vs.get()) active = a;
  });
  ctx.tick(0.0);
  CHECK(active);
  setF(lod, "range", std::any(std::vector<float>{0.0f}));
  ctx.tick(1.0);
  CHECK_FALSE(active);
}

TEST_CASE("host views mix depth ranges, explicit eyes and matrix eyes") {
  auto sensor = createX3DNode("VisibilitySensor");
  setF(sensor, "size", std::any(SFVec3f{0.1f, 0.1f, 0.1f}));
  setF(sensor, "center", std::any(SFVec3f{0, 0, -0.5f}));
  Scene scene;
  scene.addRootNode(sensor);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  // Clip z is world z: -0.5 lies in -1..1 and outside 0..1.
  std::array<ViewVolume, 2> views{};
  views[0] = {Mat4::identity(), ClipDepth::ZeroToOne, ViewEye{{1, 2, 3}}, {800, 600}};
  views[1] = {Mat4{{1,0,0,0, 0,1,0,0, 0,0,0,-1, 0,0,1,0}} * Mat4::translation({0, 0, 5}), ClipDepth::ZeroToOne};
  REQUIRE(ctx.setViews(std::span(views).first(1)));
  ctx.tick(1);
  CHECK_FALSE(getF<bool>(sensor, "isActive"));
  views[0].depth = ClipDepth::MinusOneToOne;
  REQUIRE(ctx.setViews(views));
  ctx.tick(2);
  CHECK(getF<bool>(sensor, "isActive"));
  REQUIRE(ctx.viewEye(0));
  CHECK(ctx.viewEye(0)->position == SFVec3f{1, 2, 3});
  REQUIRE(ctx.viewEye(1));
  CHECK(ctx.viewEye(1)->position.z == doctest::Approx(-5));

  // A refused list changes nothing.
  auto bad = views;
  bad[0].eye->position.x = 9;
  bad[1].pixels = {800, 0};
  CHECK_FALSE(ctx.setViews(bad));
  CHECK(ctx.viewEye(0)->position == SFVec3f{1, 2, 3});
}

TEST_SUITE_END();
