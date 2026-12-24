// camera_feed_test.cpp — the camera data a renderer needs from the feed:
// truthful cameraChanged flags, clip planes from the bound Viewpoint or
// NavigationInfo (§23.3.1, §23.4.4), the viewpoint list, and the shared
// projection and framing helpers (CameraFit.hpp).
#include "CameraFit.hpp"
#include "Visibility.hpp"
#include "HAnimIK.hpp"
#include "RuntimeSession.hpp"
#include "TransformSystem.hpp"

#include "X3DParse.hpp"
#include "doctest/doctest.h"
#include "x3d/nodes/Viewpoint.hpp"

#include <any>
#include <array>
#include <cmath>
#include <limits>
#include <memory>
#include <numbers>
#include <string>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using x3d::nodes::X3DNode;

namespace {
std::unique_ptr<RuntimeSession> load(const std::string &body) {
  return RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>" + body + "</Scene></X3D>",
      x3d::codec::Encoding::XML));
}
X3DNode *def(RuntimeSession &s, const char *name) { return s.scene().defs.at(name).get(); }
bool near(float a, float b, float eps = 1e-4f) { return std::fabs(a - b) <= eps; }
// Normalized device coordinates of world point `p` under clip matrix `m`.
SFVec3f ndc(const Mat4 &m, const SFVec3f &p) {
  const float w = m.m[3] * p.x + m.m[7] * p.y + m.m[11] * p.z + m.m[15];
  const SFVec3f c = m.transformPoint(p);
  return {c.x / w, c.y / w, c.z / w};
}
} // namespace

TEST_CASE("camera feed: delta flags camera, background and fog only when they change") {
  auto s = load("<Viewpoint DEF='V' position='0 0 10'/><Background DEF='B'/><Fog DEF='F'/>"
                "<Transform DEF='T'><Shape><Box/></Shape></Transform>");
  auto &ctx = s->context();
  auto &ex = s->extractor();
  const auto full = ex.fullSnapshot();
  CHECK(full.cameraChanged);
  CHECK(full.backgroundChanged);
  CHECK(full.fogChanged);

  // Only a Transform moves: no flag.
  REQUIRE(ctx.writeField(def(*s, "T"), "translation", std::any(SFVec3f{1, 0, 0})) ==
          FieldWriteResult::Ok);
  s->tick(0.1);
  auto d = ex.delta();
  CHECK_FALSE(d.cameraChanged);
  CHECK_FALSE(d.backgroundChanged);
  CHECK_FALSE(d.fogChanged);

  // A Background colour write sets backgroundChanged only.
  REQUIRE(ctx.writeField(def(*s, "B"), "skyColor", std::any(MFColor{SFColor{0, 0, 1}})) ==
          FieldWriteResult::Ok);
  s->tick(0.2);
  d = ex.delta();
  CHECK(d.backgroundChanged);
  CHECK_FALSE(d.cameraChanged);
  CHECK_FALSE(d.fogChanged);

  // Moving the bound Viewpoint sets cameraChanged.
  REQUIRE(ctx.writeField(def(*s, "V"), "position", std::any(SFVec3f{0, 0, 20})) ==
          FieldWriteResult::Ok);
  s->tick(0.3);
  d = ex.delta();
  CHECK(d.cameraChanged);
  CHECK_FALSE(d.backgroundChanged);
  s->tick(0.4);
  CHECK_FALSE(ex.delta().cameraChanged);

  // camera() flags against the previous camera() call.
  CHECK(ex.camera().cameraChanged);
  CHECK_FALSE(ex.camera().cameraChanged);
}

TEST_CASE("camera feed: binding another Viewpoint sets cameraChanged") {
  auto s = load("<Viewpoint DEF='A' position='0 0 10'/><Viewpoint DEF='B' position='5 0 10'/>");
  auto &ex = s->extractor();
  ex.fullSnapshot();
  REQUIRE(s->context().writeField(def(*s, "B"), "set_bind", std::any(SFBool(true))) ==
          FieldWriteResult::Ok);
  s->tick(0.1);
  CHECK(ex.delta().cameraChanged);
}

TEST_CASE("HAnimSite places an IK end effector and its accessory and bound camera") {
  auto s = load(R"(
    <NavigationInfo type='"NONE"' transitionType='"TELEPORT"'/>
    <Viewpoint DEF="Overview"/>
    <HAnimHumanoid DEF="Human" name="human" translation="4 0 0">
      <HAnimJoint DEF="Joint" name="humanoid_root" containerField="skeleton">
        <HAnimSegment name="sacrum">
          <HAnimSite DEF="Site" name="grip_tip" translation="1 0 0">
            <Shape DEF="Accessory"><Box/></Shape>
          </HAnimSite>
          <HAnimSite DEF="CameraSite" name="eye_view" translation="1 0 0">
            <Viewpoint DEF="Eye" position="0 0 2"/>
          </HAnimSite>
        </HAnimSegment>
      </HAnimJoint>
      <HAnimJoint USE="Joint" containerField="joints"/>
      <HAnimSite USE="Site" containerField="sites"/>
      <HAnimSite USE="CameraSite" containerField="viewpoints"/>
    </HAnimHumanoid>)");
  REQUIRE(s);
  auto &ctx = s->context();
  auto &ex = s->extractor();
  const auto initial = ex.fullSnapshot();
  REQUIRE(initial.added.size() == 1);
  const auto accessory = initial.added.front();
  REQUIRE(ctx.boundViewpoint() == def(*s, "Overview"));
  REQUIRE(ctx.postEvent(def(*s, "Eye"), "set_bind", SFBool{true}) == FieldWriteResult::Ok);
  s->tick(0.1);
  CHECK(ctx.boundViewpoint() == def(*s, "Eye"));
  CHECK(ex.delta().cameraChanged);
  auto eye = ex.camera().viewMatrix.inverse().transformPoint({});
  CHECK(near(eye.x, 5));
  CHECK(near(eye.y, 0));
  CHECK(near(eye.z, 2));

  const auto *site = def(*s, "Site");
  const auto siteOffset = TransformSystem::localMatrix(site, ctx.geoProjection()).transformPoint({});
  auto *joint = def(*s, "Joint");
  const auto parentWorld = ctx.worldTransformAny(def(*s, "Human"));
  const SFVec3f target{4, 1, 0};
  const auto solution = hanim::solveJointChainIK({joint}, siteOffset, parentWorld, target);
  REQUIRE(solution.size() == 1);
  // The scene overload finds the same frame above the joint.
  const auto inScene = hanim::solveJointChainIK(ctx, {joint}, siteOffset, target);
  REQUIRE(inScene.size() == 1);
  CHECK(near(inScene.front().rotation.x * inScene.front().rotation.angle,
             solution.front().rotation.x * solution.front().rotation.angle));
  CHECK(near(inScene.front().rotation.y * inScene.front().rotation.angle,
             solution.front().rotation.y * solution.front().rotation.angle));
  CHECK(near(inScene.front().rotation.z * inScene.front().rotation.angle,
             solution.front().rotation.z * solution.front().rotation.angle));
  REQUIRE(ctx.postEvent(joint, "set_rotation", solution.front().rotation) == FieldWriteResult::Ok);
  s->tick(0.2);
  const auto delta = ex.delta();
  CHECK(delta.cameraChanged);
  CHECK(delta.updatedTransform == std::vector{accessory});
  const auto attachment = ex.item(accessory).worldTransform.transformPoint({});
  CHECK(near(attachment.x, target.x));
  CHECK(near(attachment.y, target.y));
  CHECK(near(attachment.z, target.z));
  eye = ex.camera().viewMatrix.inverse().transformPoint({});
  CHECK(near(eye.x, target.x));
  CHECK(near(eye.y, target.y));
  CHECK(near(eye.z, 2));
}

TEST_CASE("HAnimHumanoid places cameras defined in viewpoints in the humanoid frame") {
  auto s = load(R"(
    <NavigationInfo type='"NONE"' transitionType='"TELEPORT"'/>
    <Viewpoint DEF="Overview"/>
    <HAnimHumanoid DEF="Human" name="human" translation="4 0 0">
      <HAnimJoint DEF="Joint" name="humanoid_root" containerField="skeleton" translation="3 0 0"/>
      <HAnimSite name="profile_view" containerField="viewpoints" translation="1 0 0">
        <Viewpoint DEF="Profile" position="0 0 2"/>
      </HAnimSite>
    </HAnimHumanoid>)");
  REQUIRE(s);
  auto &ctx = s->context();
  auto &ex = s->extractor();
  ex.fullSnapshot();
  REQUIRE(ctx.postEvent(def(*s, "Profile"), "set_bind", SFBool{true}) == FieldWriteResult::Ok);
  s->tick(0.1);
  CHECK(ctx.boundViewpoint() == def(*s, "Profile"));
  CHECK(ex.delta().cameraChanged);
  const auto eye = ex.camera().viewMatrix.inverse().transformPoint({});
  CHECK(eye == SFVec3f{5, 0, 2});

  REQUIRE(ctx.postEvent(def(*s, "Joint"), "translation", SFVec3f{9, 0, 0}) == FieldWriteResult::Ok);
  s->tick(0.2);
  CHECK_FALSE(ex.delta().cameraChanged);
  CHECK(ex.camera().viewMatrix.inverse().transformPoint({}) == eye);

  REQUIRE(ctx.postEvent(def(*s, "Human"), "translation", SFVec3f{8, 0, 0}) == FieldWriteResult::Ok);
  s->tick(0.3);
  CHECK(ex.delta().cameraChanged);
  CHECK(ex.camera().viewMatrix.inverse().transformPoint({}) == SFVec3f{9, 0, 2});
}

TEST_CASE("camera feed: clip planes from the Viewpoint, else the NavigationInfo") {
  SUBCASE("nearDistance and farDistance win") {
    auto s = load("<NavigationInfo avatarSize='2 1.6 0.75' visibilityLimit='500'/>"
                  "<Viewpoint nearDistance='0.5' farDistance='50'/>");
    const auto cam = s->extractor().camera();
    CHECK(near(cam.nearPlane, 0.5f));
    CHECK(near(cam.farPlane, 50.0f));
    CHECK(cam.farLimited);
  }
  SUBCASE("avatarSize[0] / 2 and visibilityLimit") {
    auto s = load("<NavigationInfo avatarSize='2 1.6 0.75' visibilityLimit='500'/><Viewpoint/>");
    const auto cam = s->extractor().camera();
    CHECK(near(cam.nearPlane, 1.0f));
    CHECK(near(cam.farPlane, 500.0f));
    CHECK(cam.farLimited);
  }
  SUBCASE("visibilityLimit 0 sets no far limit") {
    auto s = load("<NavigationInfo/><Viewpoint/>");
    const auto cam = s->extractor().camera();
    CHECK(near(cam.nearPlane, 0.125f)); // default avatarSize 0.25
    CHECK_FALSE(cam.farLimited);
  }
}

TEST_CASE("camera feed: clip overrides and fallback follow the layer's binding") {
  auto s = load(
      "<NavigationInfo avatarSize='2 1.6 0.75' visibilityLimit='80'/><Viewpoint/>"
      "<LayerSet order='0 1' activeLayer='1'><Layer DEF='Overlay'>"
      "<NavigationInfo DEF='A' avatarSize='4 1.6 0.75' visibilityLimit='40'/>"
      "<NavigationInfo DEF='B' avatarSize='6 1.6 0.75' visibilityLimit='60'/>"
      "<OrthoViewpoint DEF='V' nearDistance='4'/>"
      "</Layer></LayerSet>");
  auto &context = s->context();
  auto *layer = def(*s, "Overlay");
  const auto checkPlanes = [&](const X3DNode *layerNode, float nearPlane, float farPlane) {
    const auto camera = s->extractor().camera(layerNode);
    CHECK(camera.nearPlane == doctest::Approx(nearPlane));
    CHECK(camera.farPlane == doctest::Approx(farPlane));
    CHECK(camera.farLimited);
  };
  checkPlanes(nullptr, 1.0f, 80.0f);
  checkPlanes(layer, 4.0f, 40.0f);
  context.postEvent(def(*s, "B"), "set_bind", SFBool{true});
  s->tick(1);
  checkPlanes(layer, 4.0f, 60.0f);
  context.postEvent(def(*s, "V"), "nearDistance", SFFloat{-1});
  context.postEvent(def(*s, "V"), "farDistance", SFFloat{25});
  s->tick(2);
  checkPlanes(layer, 3.0f, 25.0f);
  checkPlanes(nullptr, 1.0f, 80.0f);

  // The tolerant runtime preserves the far clip when a live edit would invert
  // the pair. The authoring validator diagnoses incompatible authored pairs.
  context.postEvent(def(*s, "V"), "nearDistance", SFFloat{25});
  s->tick(3);
  checkPlanes(layer, 12.5f, 25.0f);

  context.postEvent(def(*s, "V"), "nearDistance", std::numeric_limits<SFFloat>::infinity());
  context.postEvent(def(*s, "V"), "farDistance", std::numeric_limits<SFFloat>::infinity());
  s->tick(4);
  checkPlanes(layer, 3.0f, 60.0f);
}

TEST_CASE("camera feed: an unlimited far plane stays beyond the authored near clip") {
  auto s = load("<NavigationInfo visibilityLimit='0'/><Viewpoint nearDistance='20000'/>");
  const auto camera = s->extractor().camera();
  CHECK(camera.nearPlane == 20000.0f);
  CHECK(camera.farPlane > camera.nearPlane);
  CHECK(std::isfinite(camera.farPlane));
  CHECK_FALSE(camera.farLimited);
}

TEST_CASE("camera feed: off-center orthographic projection and picking agree in non-square viewports") {
  auto s = load("<OrthoViewpoint DEF='V' position='10 20 30' fieldOfView='2 -3 6 -1'/>");
  auto &ex = s->extractor();
  ex.fullSnapshot();
  for (const ViewportRegion region : {ViewportRegion{10, 20, 600, 200},
                                      ViewportRegion{10, 20, 200, 600}}) {
    CAPTURE(region.width);
    const auto cam = ex.camera();
    REQUIRE(cam.ortho);
    const float width = static_cast<float>(region.width);
    const float height = static_cast<float>(region.height);
    const Mat4 clip = projection(cam, width / height) * cam.viewMatrix;
    const auto center = ndc(clip, {14, 18, 0});
    CHECK(near(center.x, 0));
    CHECK(near(center.y, 0));

    const auto maxCorner = ndc(clip, {16, 19, 0});
    CHECK(near(maxCorner.x, width > height ? 2.0f / 3.0f : 1.0f));
    CHECK(near(maxCorner.y, width > height ? 1.0f : 1.0f / 6.0f));
    CHECK(maxCorner.x * width == doctest::Approx(2.0f * maxCorner.y * height));

    const auto middleRay = cameraRay(cam, region, region.x + width * 0.5f, region.y + height * 0.5f);
    CHECK(near(middleRay.origin.x, 14));
    CHECK(near(middleRay.origin.y, 18));
    const auto cornerRay = cameraRay(cam, region,
        region.x + width * (maxCorner.x + 1) * 0.5f,
        region.y + height * (maxCorner.y + 1) * 0.5f);
    CHECK(near(cornerRay.origin.x, 16));
    CHECK(near(cornerRay.origin.y, 19));
    CHECK(middleRay.direction == SFVec3f{0, 0, -1});
    CHECK(cornerRay.direction == middleRay.direction);
  }

  // Lenient runtime loading keeps the authored data. Rendering and picking
  // both fall back to the default orthographic extent when either axis is invalid.
  for (const MFFloat &extents : {MFFloat{6, -3, 2, -1}, MFFloat{2, -1, 6, -1}}) {
    REQUIRE(s->context().writeField(def(*s, "V"), "fieldOfView", std::any(extents)) ==
            FieldWriteResult::Ok);
    s->tick(s->context().now() + 1);
    const auto delta = ex.delta();
    REQUIRE(delta.cameraChanged);
    const auto cam = ex.camera();
    CHECK(cam.orthoFieldOfView == extents);
    const auto center = ndc(projection(cam, 2) * cam.viewMatrix, {10, 20, 0});
    CHECK(near(center.x, 0));
    CHECK(near(center.y, 0));
    const auto ray = cameraRay(cam, {10, 20, 400, 200}, 410, 220);
    CHECK(near(ray.origin.x, 12));
    CHECK(near(ray.origin.y, 21));
  }
}

TEST_CASE("camera feed: viewpoints() lists every viewpoint of the layer with its pose") {
  auto s = load("<Viewpoint DEF='Front' description='Front' position='0 0 10'/>"
                "<Transform translation='100 0 0'>"
                "  <OrthoViewpoint DEF='Side' description='Side' position='0 0 5'"
                "                  fieldOfView='-2 -2 2 2' nearDistance='0.5'/>"
                "</Transform>");
  auto &ctx = s->context();
  const auto list = ctx.viewpoints();
  REQUIRE(list.size() == 2);
  CHECK(list[0].description == "Front");
  CHECK(list[0].bound);
  CHECK(list[0].id == ctx.idOf(def(*s, "Front")));
  CHECK(near(list[0].worldPose.m[14], 10.0f));
  CHECK_FALSE(list[0].camera.ortho);
  CHECK(list[1].description == "Side");
  CHECK_FALSE(list[1].bound);
  CHECK(near(list[1].worldPose.m[12], 100.0f));
  CHECK(near(list[1].worldPose.m[14], 5.0f));
  CHECK(list[1].camera.ortho);
  CHECK(list[1].camera.orthoFieldOfView.size() == 4);
  CHECK(near(list[1].camera.nearPlane, 0.5f));
}

TEST_CASE("camera feed: viewpoints() agrees with worldOf() and follows moves and edits") {
  auto s = load("<Transform DEF='Far' translation='5 0 0'>"
                "  <Transform translation='0 3 0'><Viewpoint DEF='A' description='A'/></Transform>"
                "  <Transform DEF='Empty' translation='1 1 1'><Shape><Box/></Shape></Transform>"
                "</Transform>"
                "<Transform translation='0 0 -9'><Viewpoint USE='A'/>"
                "  <OrthoViewpoint DEF='B' description='B'/></Transform>");
  auto &ctx = s->context();
  const auto agree = [&](std::size_t count) {
    const auto list = ctx.viewpoints();
    REQUIRE(list.size() == count);
    for (const auto &view : list) {
      const auto expected = ctx.worldOf(view.node) * ctx.viewpointLocalPose(*view.node);
      for (int i = 0; i < 16; ++i) CHECK(near(view.worldPose.m[i], expected.m[i]));
    }
  };
  agree(2);
  REQUIRE(ctx.writeField(def(*s, "Far"), "translation", std::any(SFVec3f{7, 0, 0})) == FieldWriteResult::Ok);
  s->tick(0.1);
  agree(2);
  CHECK(near(ctx.viewpoints()[0].worldPose.m[12], 7.0f));
  // A branch that held no viewpoint gets one.
  auto added = std::make_shared<x3d::nodes::Viewpoint>();
  REQUIRE(ctx.writeField(def(*s, "Empty"), "children",
                         std::any(MFNode{added})) == FieldWriteResult::Ok);
  s->tick(0.2);
  agree(3);
  REQUIRE(ctx.writeField(def(*s, "Empty"), "children", std::any(MFNode{})) == FieldWriteResult::Ok);
  s->tick(0.3);
  agree(2);
}

TEST_CASE("camera feed: sceneViewpoints() lists every layer in document order") {
  auto s = load("<Viewpoint DEF='Before' description='Before'/>"
                "<LayerSet activeLayer='1' order='1 2'>"
                "  <Layer><Viewpoint DEF='First' description='First'/></Layer>"
                "  <Layer><Viewpoint DEF='Second' description='Second'/></Layer>"
                "</LayerSet>"
                "<Group><Viewpoint DEF='After' description='After'/></Group>");
  auto &ctx = s->context();
  const auto list = ctx.sceneViewpoints();
  REQUIRE(list.size() == 4);
  CHECK(list[0].description == "Before");
  CHECK(list[1].description == "First");
  CHECK(list[2].description == "Second");
  CHECK(list[3].description == "After");
  CHECK(list[1].bound); // each layer binds its own first viewpoint
  CHECK(list[2].bound);
  CHECK(ctx.viewpoints().size() == 1); // the active layer alone

  auto plain = load("<Viewpoint description='A'/><Viewpoint description='B'/>");
  const auto same = plain->context().sceneViewpoints();
  REQUIRE(same.size() == 2);
  CHECK(same[0].description == "A");
  CHECK(same[1].description == "B");
}

TEST_CASE("camera feed: viewpoints() reports ViewpointGroup nesting, displayed and proximity") {
  // §23.4.7: displayed hides a group from the list; a non-zero size limits the
  // group to a proximity box (center, size in the group's frame) around the viewer.
  auto s = load("<Viewpoint DEF='Start' description='Start' position='0 0 10'/>"
                "<ViewpointGroup DEF='Outer' description='Tour' retainUserOffsets='true'>"
                "  <Viewpoint DEF='Free' description='Free'/>"
                "  <ViewpointGroup DEF='Hidden' description='Hidden' displayed='false'>"
                "    <Viewpoint DEF='Secret' description='Secret'/>"
                "  </ViewpointGroup>"
                "</ViewpointGroup>"
                "<Transform translation='100 0 0'>"
                "  <ViewpointGroup DEF='Room' description='Room' center='0 0 5' size='4 4 4'>"
                "    <Viewpoint DEF='Inside' description='Inside'/>"
                "  </ViewpointGroup>"
                "</Transform>");
  auto &ctx = s->context();
  auto byName = [&](const std::vector<ViewpointDesc> &list, const char *name) {
    for (const auto &d : list)
      if (d.node == def(*s, name)) return d;
    FAIL("viewpoint not listed: " << name);
    return ViewpointDesc{};
  };
  auto list = ctx.viewpoints();
  REQUIRE(list.size() == 4);

  const auto start = byName(list, "Start");
  CHECK(start.groups.empty());
  CHECK(start.usable);
  CHECK(start.listed);

  const auto free = byName(list, "Free");
  REQUIRE(free.groups.size() == 1);
  CHECK(free.groups[0].node == def(*s, "Outer"));
  CHECK(ctx.nodeById(free.groups[0].id) == def(*s, "Outer"));
  CHECK(free.groups[0].description == "Tour");
  CHECK(free.groups[0].retainUserOffsets);
  CHECK(free.groups[0].inRange); // size 0 0 0: always usable
  CHECK(free.listed);

  const auto secret = byName(list, "Secret");
  REQUIRE(secret.groups.size() == 2);
  CHECK(secret.groups[0].node == def(*s, "Outer"));
  CHECK(secret.groups[1].node == def(*s, "Hidden"));
  CHECK_FALSE(secret.groups[1].displayed);
  CHECK(secret.usable);
  CHECK_FALSE(secret.listed);

  // The viewer at (0 0 10) is far from the room's box around (100 0 5).
  auto inside = byName(list, "Inside");
  REQUIRE(inside.groups.size() == 1);
  CHECK_FALSE(inside.groups[0].inRange);
  CHECK_FALSE(inside.usable);
  CHECK_FALSE(inside.listed);
  CHECK(ctx.viewpointGroupsOf(def(*s, "Inside")).size() == 1);

  // Move the viewer into the box: the room's viewpoint becomes usable and listed.
  REQUIRE(ctx.writeField(def(*s, "Start"), "position", std::any(SFVec3f{101, 1, 6})) ==
          FieldWriteResult::Ok);
  s->tick(0.1);
  list = ctx.viewpoints();
  inside = byName(list, "Inside");
  CHECK(inside.groups[0].inRange);
  CHECK(inside.usable);
  CHECK(inside.listed);
}

TEST_CASE("camera feed: shared ViewpointGroups use a complete eligible placement") {
  auto s = load(R"(
    <Viewpoint DEF='Start' position='98 0 10'/>
    <ViewpointGroup DEF='Hidden' displayed='false'>
      <Viewpoint DEF='Shared' description='Shared'/>
    </ViewpointGroup>
    <Transform>
      <ViewpointGroup DEF='Outer' description='Outer' center='0 0 10' size='4 4 4'>
        <ViewpointGroup DEF='Inner' description='Inner' center='0 0 10' size='4 4 4'
                        retainUserOffsets='true'>
          <Viewpoint USE='Shared'/>
        </ViewpointGroup>
      </ViewpointGroup>
    </Transform>
    <Transform translation='100 0 0'>
      <ViewpointGroup USE='Outer'/>
    </Transform>
  )");
  auto &ctx = s->context();
  auto checkShared = [&](bool listed, const char *group) {
    const auto views = ctx.viewpoints();
    REQUIRE(views.size() == 2);
    CHECK(views[1].node == def(*s, "Shared"));
    CHECK(views[1].listed == listed);
    CHECK(views[1].usable); // the hidden root occurrence is always in range
    REQUIRE(views[1].groups.size() == (listed ? 2 : 1));
    CHECK(views[1].groups[0].node == def(*s, group));
    if (listed) {
      CHECK(views[1].groups[1].node == def(*s, "Inner"));
      CHECK(views[1].groups[1].retainUserOffsets);
      CHECK(views[1].groups[1].inRange);
    }
    const auto groups = ctx.viewpointGroupsOf(def(*s, "Shared"));
    REQUIRE(groups.size() == views[1].groups.size());
    CHECK(groups[0].node == def(*s, group));
  };
  checkShared(true, "Outer"); // lower face of the transformed group's box
  ctx.postEvent(def(*s, "Start"), "position", SFVec3f{97.99f, 0, 10});
  s->tick(1);
  checkShared(false, "Hidden");
  ctx.postEvent(def(*s, "Start"), "position", SFVec3f{102, 0, 10});
  s->tick(2);
  checkShared(true, "Outer"); // upper face
  ctx.postEvent(def(*s, "Inner"), "center", SFVec3f{-100, 0, 10});
  s->tick(3);
  checkShared(false, "Hidden"); // no single placement satisfies both boxes
}

TEST_CASE("camera feed: fitCamera frames an off-origin scene inside the frustum") {
  Aabb box;
  box.expand(SFVec3f{99, -1, -1});
  box.expand(SFVec3f{101, 1, 1});
  const float fov = 0.7854f;
  const auto cam = fitCamera(box, fov, SFVec3f{0.45f, 0.35f, 1.0f}, 1.25f);
  const Mat4 clip = projection(cam, 16.0f / 9.0f) * cam.viewMatrix;
  for (float x : {99.0f, 101.0f})
    for (float y : {-1.0f, 1.0f})
      for (float z : {-1.0f, 1.0f}) {
        const SFVec3f c = ndc(clip, SFVec3f{x, y, z});
        CHECK(std::fabs(c.x) <= 1.0f);
        CHECK(std::fabs(c.y) <= 1.0f);
        CHECK(c.z >= -1.0f);
        CHECK(c.z <= 1.0f);
      }
}

TEST_CASE("camera feed: verticalFov widens the min-dimension angle for a tall viewport") {
  CameraDesc cam;
  cam.fieldOfView = 0.8f;
  CHECK(near(verticalFov(cam, 2.0f), 0.8f));
  CHECK(near(verticalFov(cam, 0.5f), 2.0f * std::atan(std::tan(0.4f) / 0.5f)));
}

TEST_CASE("camera feed: perspective preserves the shorter angle at extreme aspects") {
  constexpr double pi = std::numbers::pi_v<double>;
  auto s = load("<Viewpoint fieldOfView='3.1415925'/>");
  const auto camera = s->extractor().camera();
  REQUIRE(camera.fieldOfView < std::numbers::pi_v<float>);
  for (const float aspect : {1.0e-9f, 1.0e9f}) {
    CAPTURE(aspect);
    const Mat4 matrix = projection(camera, aspect);
    REQUIRE(matrix.m[0] > 0.0f);
    REQUIRE(matrix.m[5] > 0.0f);
    const double tanHorizontal = 1.0 / matrix.m[0];
    const double tanVertical = 1.0 / matrix.m[5];
    CHECK((tanHorizontal / tanVertical) / aspect == doctest::Approx(1.0).epsilon(1e-6));
    const double shorter = 2.0 * std::atan(std::min(tanHorizontal, tanVertical));
    const double longer = 2.0 * std::atan(std::max(tanHorizontal, tanVertical));
    CHECK(shorter == doctest::Approx(camera.fieldOfView).epsilon(1e-8));
    CHECK(longer > shorter);
    CHECK(longer <= pi);
  }
}

TEST_CASE("camera feed: declared angle units produce the same perspective projection") {
  auto degrees = RuntimeSession::create(x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><head>"
      "<unit category='angle' name='degree' conversionFactor='0.017453292519943295'/>"
      "</head><Scene><Viewpoint fieldOfView='90'/></Scene></X3D>"));
  auto radians = load("<Viewpoint fieldOfView='1.5707963267948966'/>");
  const auto camera = degrees->extractor().camera();
  CHECK(camera.fieldOfView == doctest::Approx(std::numbers::pi_v<float> / 2.0f));
  CHECK(projection(camera, 2.0f).m == projection(radians->extractor().camera(), 2.0f).m);
}

TEST_CASE("camera feed: indexed pixel rays follow the selected wall and its finite clip range") {
  auto session = load("<Viewpoint position='0 0 10'/>");
  // Zero-to-one perspective with near 1 and far 5, shifted horizontally.
  Mat4 wall{{2,0,0,0, 0,2,0,0, -.5f,0,-1.25f,-1, 0,0,-1.25f,0}};
  auto left = wall * Mat4::translation({0,0,-10});
  wall.m[8] = .5f;
  auto right = wall * Mat4::translation({0,0,-10});
  REQUIRE(session->setViewVolumes(std::array{left, right}, {}, ClipDepth::ZeroToOne,
                                  std::array{ViewPixels{200,200}, ViewPixels{600,400}}));
  session->tick(0);
  for (unsigned i : {1u, 0u}) {
    session->fullSnapshot(i);
    auto camera = session->extractor().camera();
    float range = 0;
    auto ray = cameraRay(camera, {10,20,800,600}, i ? 310.f : 110.f, i ? 220.f : 120.f, &range);
    CHECK(near(ray.origin.x, i ? .25f : -.25f));
    CHECK(near(ray.origin.y, 0));
    CHECK(near(ray.origin.z, 9));
    CHECK(near(ray.pointAt(range).z, 5));
  }
}

TEST_CASE("camera feed: parallel walls unproject reversed depth without a perspective eye") {
  auto session = load("<Viewpoint/>");
  Mat4 clip{{.5f,0,0,0, 0,.5f,0,0, 0,0,.25f,0, -2,0,-1.25f,1}};
  REQUIRE(session->setViewVolumes(std::array{clip}, {}, ClipDepth::ZeroToOne));
  float range = 0;
  const auto ray = cameraRay(session->extractor().camera(), {0,0,100,100}, 50, 50, &range);
  CHECK(near(ray.origin.x, 4));
  CHECK(near(ray.origin.z, 9));
  CHECK(near(ray.direction.z, -1));
  CHECK(near(range, 4));
}

TEST_CASE("Off-axis projection preserves wall skew at finite and infinite reverse depth") {
  const SFVec3f eye{.5f, -.25f, 0}, ll{-1, -1, -2}, lr{1, -1, -2}, ul{-1, 1, -2};
  for (bool limited : {false, true}) {
    const auto p = reverseOffAxisProjection(eye, ll, lr, ul, 1, 10, limited);
    CHECK(p.m[8] == -.5f);
    CHECK(p.m[9] == .25f);
    CHECK(-p.m[10] + p.m[14] == doctest::Approx(1));
    CHECK(-p.m[10] + p.m[14] / (limited ? 10.f : std::numeric_limits<float>::infinity()) ==
          doctest::Approx(0));
    CHECK(Frustum(p * offAxisView(eye, ll, lr, ul)).count == (limited ? 6 : 5));
  }
}
