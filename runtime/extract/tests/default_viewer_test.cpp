#include "RuntimeSessionDecl.hpp"
#include "X3DParse.hpp"
#include "NavigationSystem.hpp"
#include "doctest/doctest.h"

#include <any>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::core;

namespace {
void sameMatrix(const Mat4 &actual, const Mat4 &expected) {
  for (int i = 0; i < 16; ++i) CHECK(actual.m[i] == doctest::Approx(expected.m[i]));
}
} // namespace

TEST_CASE("Unbound viewer: the Viewpoint default pose, with effective head tracking") {
  auto implicit = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene/></X3D>"));
  auto authored = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Viewpoint/></Scene></X3D>"));
  auto &ctx = implicit->context();
  CHECK(ctx.boundViewpoint() == nullptr);
  CHECK(implicit->scene().rootNodes.empty());
  // §23.4.7: the viewer sits at the Viewpoint default position (0 0 10).
  sameMatrix(ctx.viewMatrix(), Mat4::translation(SFVec3f{0, 0, 10}).inverse());
  CHECK(ctx.cameraWorldPosition().z == doctest::Approx(10));
  sameMatrix(ctx.viewMatrix(), authored->context().viewMatrix());
  // The authored query still reports that no authored viewpoint is bound.
  sameMatrix(ctx.boundViewpointWorldPose(), Mat4::identity());

  const SFVec3f head{1, 2, -3};
  const SFRotation rotation{0, 1, 0, 0.7f};
  ctx.setHeadPose(head, rotation);
  authored->context().setHeadPose(head, rotation);
  sameMatrix(ctx.viewMatrix(), authored->context().viewMatrix());
  CHECK(ctx.cameraWorldPosition().x == doctest::Approx(1));
  CHECK(ctx.cameraWorldPosition().y == doctest::Approx(2));
  CHECK(ctx.cameraWorldPosition().z == doctest::Approx(7));
  sameMatrix(implicit->extractor().camera().viewMatrix, ctx.viewMatrix());

  const auto worldPose = Mat4::translation(SFVec3f{20, 30, 40});
  ctx.setViewerWorldPose(worldPose);
  sameMatrix(ctx.viewMatrix(), worldPose.inverse());
  ctx.setHeadPose(SFVec3f{4, 5, 6}, rotation);
  sameMatrix(ctx.viewMatrix(), worldPose.inverse());
  ctx.clearViewerWorldPose();
  authored->context().setHeadPose(SFVec3f{4, 5, 6}, rotation);
  sameMatrix(ctx.viewMatrix(), authored->context().viewMatrix());

  // Later topology discovery binds a real viewpoint and keeps stored tracking.
  auto incoming = x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene><Viewpoint/></Scene></X3D>");
  implicit->scene().addRootNode(incoming.scene.rootNodes.front());
  ctx.buildSceneGraph(implicit->scene());
  CHECK(ctx.boundViewpoint() != nullptr);
  sameMatrix(ctx.viewMatrix(),
             (Mat4::translation(SFVec3f{0, 0, 10}) *
              Mat4::translation(SFVec3f{4, 5, 6}) * Mat4::rotation(rotation)).inverse());
  // The fallback also exists on the low-level context before scene wiring.
  X3DExecutionContext empty;
  empty.setHeadPose(head, rotation);
  sameMatrix(empty.viewMatrix(),
             (Mat4::translation(SFVec3f{0, 0, 10}) * Mat4::translation(head) *
              Mat4::rotation(rotation)).inverse());
}

TEST_CASE("Unbound viewer: LOD selection starts at (0 0 10) and follows head tracking") {
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LOD range='5'>
        <Shape><Box/></Shape><Shape><Sphere/></Shape>
      </LOD>
    </Scene></X3D>)"));
  CHECK(session->context().boundViewpoint() == nullptr);
  auto initial = session->fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  CHECK(session->extractor().item(initial.added.front()).geometry.node->nodeTypeName() ==
        "Sphere");
  session->context().setHeadPose({0, 0, -10}, {0, 0, 1, 0}); // back to the origin
  session->tick(0);
  auto changed = session->delta();
  REQUIRE(changed.added.size() == 1);
  CHECK(session->extractor().item(changed.added.front()).geometry.node->nodeTypeName() ==
        "Box");
}

TEST_CASE("Unbound viewer: FLY moves the default camera and reports each pose to sensors") {
  for (const bool pop : {false, true}) {
    CAPTURE(pop);
    SessionOptions options;
    options.interaction.navigation = true;
    auto session = RuntimeSession::create(x3d::codec::parseDocument(std::string(
        "<X3D profile='Full' version='4.0'><Scene>"
        "<NavigationInfo type='\"FLY\"' speed='2'/>"
        "<ProximitySensor DEF='Probe' size='100 100 100'/>") +
        (pop ? "<Viewpoint DEF='VP'/>" : "") + "</Scene></X3D>"), options);
    auto &ctx = session->context();
    const auto probe = session->scene().resolve("Probe");
    std::vector<std::pair<double, float>> poses;
    ctx.observe(probe.get(), "position_changed", [&](const auto &event) {
      poses.emplace_back(event.time, std::any_cast<SFVec3f>(event.value).z);
    });

    session->tick(0);
    if (pop) {
      const auto vp = session->scene().resolve("VP");
      REQUIRE(ctx.boundViewpoint() == vp.get());
      ctx.postEvent(vp.get(), "set_bind", SFBool{false});
    }
    session->navigation()->setMove(1, 0, 0);
    session->tick(0.25);
    session->tick(0.5);
    CHECK(ctx.boundViewpoint() == nullptr);
    CHECK(ctx.viewpoints(nullptr).size() == (pop ? 1 : 0));
    CHECK((poses == std::vector<std::pair<double, float>>{{0, 10}, {0.25, 9.5f}, {0.5, 9}}));
    CHECK(ctx.cameraWorldPosition().z == doctest::Approx(9));
    sameMatrix(session->extractor().camera().viewMatrix,
               Mat4::translation(SFVec3f{0, 0, -9}));

    session->navigation()->setMove(0, 0, 0);
    session->navigation()->resetView();
    session->tick(0.75);
    CHECK(ctx.cameraWorldPosition().z == doctest::Approx(10));
  }
}

TEST_CASE("Unbound viewer: empty layers keep independent navigation poses") {
  SessionOptions options;
  options.interaction.navigation = true;
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LayerSet DEF='Layers' activeLayer='1' order='1 2'>
        <Layer DEF='A'><NavigationInfo type='"FLY"'/></Layer>
        <LayoutLayer DEF='B'><NavigationInfo type='"FLY"'/></LayoutLayer>
      </LayerSet>
    </Scene></X3D>)"), options);
  auto &ctx = session->context();
  const auto layers = session->scene().resolve("Layers");
  const auto a = session->scene().resolve("A");
  const auto b = session->scene().resolve("B");
  session->tick(0);
  REQUIRE(ctx.activeLayer() == a.get());
  session->navigation()->setMove(1, 0, 0);
  session->tick(1);
  CHECK(ctx.cameraWorldPosition(a.get()).z == doctest::Approx(9));
  CHECK(ctx.cameraWorldPosition(b.get()).z == doctest::Approx(10));
  CHECK(ctx.cameraOf(b.get()).ortho);

  ctx.postEvent(layers.get(), "activeLayer", SFInt32{2});
  session->tick(1.5);
  REQUIRE(ctx.activeLayer() == b.get());
  CHECK(ctx.cameraWorldPosition(a.get()).z == doctest::Approx(9));
  CHECK(ctx.cameraWorldPosition(b.get()).z == doctest::Approx(9.5));
  CHECK(ctx.cameraOf(b.get()).ortho);
  CHECK(ctx.viewpoints(b.get()).empty());

  ctx.postEvent(layers.get(), "activeLayer", SFInt32{1});
  session->navigation()->setMove(0, 0, 0);
  session->tick(2);
  CHECK(ctx.cameraWorldPosition().z == doctest::Approx(9));
  CHECK(ctx.cameraWorldPosition(b.get()).z == doctest::Approx(9.5));
}

TEST_CASE("Unbound viewer: continuous bind and unbind preserve the navigated eye") {
  SessionOptions options;
  options.interaction.navigation = true;
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Viewpoint DEF='VP' jump='false' position='30 0 10'/>
      <NavigationInfo type='"FLY"'/>
    </Scene></X3D>)"), options);
  auto &ctx = session->context();
  const auto vp = session->scene().resolve("VP");
  session->tick(0);
  const auto authored = ctx.cameraPose();
  ctx.postEvent(vp.get(), "set_bind", SFBool{false});
  session->tick(1);
  CHECK(ctx.boundViewpoint() == nullptr);
  sameMatrix(ctx.cameraPose(), authored);

  session->navigation()->setMove(1, 0, 0);
  session->tick(2);
  REQUIRE(ctx.cameraWorldPosition().z == doctest::Approx(9));
  session->navigation()->setMove(0, 0, 0);
  const auto navigated = ctx.cameraPose();
  ctx.postEvent(vp.get(), "set_bind", SFBool{true});
  session->tick(3);
  CHECK(ctx.boundViewpoint() == vp.get());
  sameMatrix(ctx.cameraPose(), navigated);
  CHECK(ctx.boundViewpointWorldPose().transformPoint(SFVec3f{}).z == doctest::Approx(10));
}

TEST_CASE("Unbound viewer: the default EXAMINE camera accepts gestures and viewAll") {
  SessionOptions options;
  options.interaction.navigation = true;
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Transform translation='6 0 0'><Shape><Box/></Shape></Transform>
    </Scene></X3D>)"), options);
  auto &ctx = session->context();
  session->tick(0);
  CHECK(ctx.boundNavigationInfo() == nullptr);
  CHECK(session->navigation()->activeMode() == NavigationMode::Examine);

  session->navigation()->zoom(0.69314718f); // ln(2) halves the distance to the pivot.
  session->tick(1);
  CHECK(ctx.cameraWorldPosition().z == doctest::Approx(5));
  session->navigation()->viewAll();
  session->tick(2);
  CHECK(ctx.cameraWorldPosition().x == doctest::Approx(6));
  sameMatrix(session->extractor().camera().viewMatrix, ctx.viewMatrix());
  CHECK(ctx.boundViewpoint() == nullptr);
  CHECK(ctx.viewpoints(nullptr).empty());
}

TEST_CASE("Unbound viewer: FLY applies avatar collision while using the default camera") {
  SessionOptions options;
  options.interaction.navigation = true;
  auto session = RuntimeSession::create(x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <NavigationInfo type='"FLY"' speed='2'/>
      <Collision DEF='Wall'>
        <Transform translation='0 0 8'><Shape><Box size='5 5 0.5'/></Shape></Transform>
      </Collision>
    </Scene></X3D>)"), options);
  auto &ctx = session->context();
  const auto wall = session->scene().resolve("Wall");
  std::vector<double> contacts;
  ctx.observe(wall.get(), "collideTime", [&](const auto &event) { contacts.push_back(event.time); });
  session->tick(0);
  session->navigation()->setMove(1, 0, 0);
  session->tick(1);
  CHECK(ctx.boundViewpoint() == nullptr);
  CHECK(ctx.cameraWorldPosition().z == doctest::Approx(8.5));
  CHECK(contacts == std::vector<double>{1});
}
