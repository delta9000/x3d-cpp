// Camera pose, Billboard orientation and LOD selection, including GeoLOD tiles.
#include "view_dependent_test_detail.hpp"

#include "Billboard.hpp"
#include "LODSelection.hpp"
#include "PickSystem.hpp"
#include "SceneExtractor.hpp"
#include "ViewDependentSystem.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "doctest/doctest.h"
#include "x3d/sdk.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::feq;
using x3d::test::setF;
using x3d::test::view_dependent_detail::getF;
using x3d::test::view_dependent_detail::localGeoOrigin;

TEST_SUITE_BEGIN("view_dependent_billboard_lod");

TEST_CASE("multiview: invalid eyes and slots cannot silently select another view") {
  auto session = RuntimeSession::create(x3d::sdk::parseDocument(
      "<X3D><Scene><Shape><Box/></Shape></Scene></X3D>"));
  auto &ctx = session->context();
  const auto inf = std::numeric_limits<float>::infinity();
  Mat4 invalid = Mat4::identity();
  invalid.m[12] = inf;
  std::array volumes{invalid, Mat4::identity()};
  REQUIRE(session->setViewVolumes(volumes));
  CHECK_FALSE(ctx.viewEye(0));
  CHECK_FALSE(ctx.viewEye(1)); // parallel projection
  CHECK_THROWS_AS(session->fullSnapshot(1), std::out_of_range);
  std::array eyes{ViewEye{{-2,0,0}}, ViewEye{{2,0,0}}};
  REQUIRE(session->setViewVolumes(volumes, eyes));
  CHECK_FALSE(ctx.viewEye(0));
  REQUIRE(ctx.viewEye(1));
  CHECK(ctx.viewEye(1)->position.x == 2);
  eyes[1].position.x = inf;
  CHECK_FALSE(session->setViewVolumes(volumes, eyes));
  CHECK_FALSE(session->setViewVolumes(volumes, std::span(eyes).first(1)));
  eyes[1] = {{3,0,0}, {0,0,0}};
  CHECK_FALSE(session->setViewVolumes(volumes, eyes));
  REQUIRE(ctx.viewEye(1));
  CHECK(ctx.viewEye(1)->position.x == 2);
  REQUIRE(session->setViewVolumes({}));
  CHECK_THROWS_AS(session->delta(1), std::out_of_range);
  CHECK_THROWS_AS(session->pickAll(std::nullopt, 1, 1), std::out_of_range);
}

TEST_CASE("multiview: the same single eye retains the LOD path and Billboard matrix") {
  auto session = RuntimeSession::create(x3d::sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Transform translation='1 2 0'>
        <LOD range='8'><Shape><Sphere/></Shape>
          <Billboard axisOfRotation='0 0 0'><Shape><Box/></Shape></Billboard>
        </LOD>
      </Transform>
    </Scene></X3D>)"));
  session->tick(0);
  const auto first = session->fullSnapshot();
  REQUIRE(first.added.size() == 1);
  auto &ex = session->extractor();
  const auto path = ex.item(first.added[0]).path;
  const auto matrix = ex.item(first.added[0]).worldTransform.m;
  const Mat4 projection{{1,0,0,0, 0,1,0,0, 0,0,-2,-1, 0,0,-4,0}};
  const auto clip = projection * Mat4::translation({0,0,-10});
  REQUIRE(session->setViewVolumes(std::array{clip}));
  session->tick(1);
  const auto indexed = session->fullSnapshot(0);
  REQUIRE(indexed.added.size() == 1);
  CHECK(ex.item(indexed.added[0]).path == path);
  CHECK(ex.item(indexed.added[0]).worldTransform.m == matrix);
  // A quarter-turn of the wall around the optical axis changes up alone.
  const Mat4 roll{{0,-1,0,0, 1,0,0,0, 0,0,1,0, 0,0,0,1}};
  REQUIRE(session->setViewVolumes(std::array{clip * roll}));
  const auto *eye = session->context().viewEye(0);
  REQUIRE(eye);
  CHECK(eye->position == SFVec3f{0,0,10});
  CHECK(eye->up == SFVec3f{-1,0,0});
}

TEST_CASE("multiview: proximity and transform sensors use the canonical hierarchy") {
  auto session = RuntimeSession::create(x3d::sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Transform DEF='Target'/>
      <LOD range='5'>
        <Group>
          <ProximitySensor DEF='P' size='4 4 4'/>
          <TransformSensor DEF='T' size='4 4 4'>
            <Transform USE='Target' containerField='targetObject'/>
          </TransformSensor>
        </Group>
        <Group/>
      </LOD>
      <ProximitySensor DEF='Outside' size='4 4 4'/>
      <VisibilitySensor DEF='Visible' size='1 1 1'/>
    </Scene></X3D>)"));
  const std::array volumes{Mat4::translation({0,0,-8}), Mat4::identity()};
  const std::array eyes{ViewEye{{0,0,8}}, ViewEye{{0,0,0}}};
  REQUIRE(session->setViewVolumes(volumes, eyes));
  const auto active = [&](const char *name) {
    return getF<bool>(session->scene().resolve(name), "isActive");
  };
  session->tick(0);
  CHECK_FALSE(active("P"));
  CHECK_FALSE(active("T"));
  CHECK_FALSE(active("Outside"));
  CHECK(active("Visible"));
  REQUIRE(session->context().setViewerWorldPose(Mat4::translation({0,0,1})));
  session->tick(1);
  session->fullSnapshot(0);
  CHECK(active("P"));
  CHECK(active("T"));
  CHECK(active("Outside"));
  CHECK(getF<SFVec3f>(session->scene().resolve("P"), "position_changed").z == 1);
}

TEST_CASE("multiview: stereo LOD has one tracked event stream and two picked children") {
  namespace sdk = x3d::sdk;
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LOD DEF='Levels' range='5'>
        <Shape DEF='Near'><Box/></Shape>
        <Shape DEF='Far'><Sphere/></Shape>
      </LOD>
    </Scene></X3D>)"));
  auto &ctx = session->context();
  auto &ex = session->extractor();
  const auto lod = session->scene().resolve("Levels");
  std::vector<int> levels;
  ctx.observe(lod.get(), "level_changed", [&](const X3DExecutionContext::FieldEvent &event) {
    levels.push_back(std::any_cast<SFInt32>(event.value));
  });
  // The clip centre of this asymmetric frustum is not the projection centre.
  const Mat4 projection{{1,0,0,0, 0,1,0,0, 0.25f,-0.5f,-1.25f,-1, 0,0,-2.25f,0}};
  std::array volumes{projection * Mat4::translation({0,0,-4.97f}),
                     projection * Mat4::translation({0,0,-5.03f})};
  REQUIRE(session->setViewVolumes(volumes));
  REQUIRE(ctx.setViewerWorldPose(Mat4::translation({0,0,5})));
  session->tick(0);
  CHECK(levels == std::vector<int>{1});
  const Ray ray{{0,0,10}, {0,0,-1}};
  const auto check = [&](std::size_t view, const char *name) {
    const auto shape = session->scene().resolve(name);
    const auto frame = session->fullSnapshot(view);
    REQUIRE(frame.added.size() == 1);
    CHECK(ex.item(frame.added.front()).path.back() == shape.get());
    const auto hits = session->pickAll(ray, 1, view);
    REQUIRE(hits.total == 1);
    CHECK(hits.hits.front().node == shape.get());
    CHECK(hits.hits.front().itemId == frame.added.front());
    CHECK(ctx.pickForView(ray, view).node == shape.get());
    CHECK(session->delta(view).added.empty());
  };
  check(1, "Far");
  check(0, "Near");
  CHECK(ctx.pick(ray).node == session->scene().resolve("Far").get());
  const auto canonical = session->delta();
  REQUIRE(canonical.added.size() == 1);
  CHECK(ex.item(canonical.added.front()).path.back() == session->scene().resolve("Far").get());
  std::swap(volumes[0], volumes[1]);
  REQUIRE(session->setViewVolumes(volumes));
  session->tick(1);
  check(0, "Far");
  check(1, "Near");
  CHECK(levels == std::vector<int>{1});
  REQUIRE(ctx.setViewerWorldPose(Mat4::translation({0,0,4})));
  session->tick(2);
  CHECK(levels == std::vector<int>{1, 0});
}

TEST_CASE("multiview: CAVE Billboards use the wall eye and up in snapshots, deltas and picks") {
  namespace sdk = x3d::sdk;
  auto session = sdk::RuntimeSession::create(sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Billboard axisOfRotation='0 0 0'>
        <Transform translation='0 0 2'>
          <Shape><Box size='0.5 0.5 0.5'/></Shape>
          <PointLight location='0 0 0'/>
        </Transform>
      </Billboard>
    </Scene></X3D>)"));
  const std::array matrices{Mat4::identity(), Mat4::identity()};
  std::array eyes{sdk::ViewEye{{0,0,4}}, sdk::ViewEye{{4,0,0}, {0,0,1}}};
  REQUIRE(session->setViewVolumes(matrices, eyes));
  session->tick(0);
  const auto &ex = session->extractor();
  const Ray ray{{2,0,10}, {0,0,-1}};
  auto first = session->fullSnapshot(0);
  REQUIRE(first.added.size() == 1);
  CHECK(ex.item(first.added.front()).worldTransform.m[14] == doctest::Approx(2));
  CHECK(session->pickAll(ray, 1, 0).total == 0);
  auto second = session->delta(1);
  REQUIRE(second.added.size() == 1);
  CHECK(second.removed == first.added);
  const auto &world = ex.item(second.added.front()).worldTransform;
  CHECK(world.m[12] == doctest::Approx(2));
  CHECK(world.m[6] == doctest::Approx(1));
  REQUIRE(ex.snapshotLights().size() == 1);
  CHECK(ex.snapshotLights().front().worldLocation.x == doctest::Approx(2));
  CHECK(session->pickAll(ray, 1, 1).total == 1);
  CHECK(session->pickAll(ray, 1).total == 0);
  eyes[1].position = {-4,0,0};
  REQUIRE(session->setViewVolumes(matrices, eyes));
  session->tick(1);
  const auto moved = session->delta(1);
  CHECK(moved.updatedTransform == second.added);
  CHECK(ex.item(second.added.front()).worldTransform.m[12] == doctest::Approx(-2));
  CHECK(session->pickAll(ray, 1, 1).total == 0);
}

TEST_CASE("multiview: forced LOD steps once per tick independently of view read order") {
  auto session = RuntimeSession::create(x3d::sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LOD DEF='L' range='5 10' forceTransitions='true'>
        <Shape DEF='Near'><Box/></Shape>
        <Shape DEF='Mid'><Sphere/></Shape>
        <Shape DEF='Far'><Cone/></Shape>
      </LOD>
    </Scene></X3D>)"));
  const std::array matrices{Mat4::identity(), Mat4::identity()};
  std::array eyes{ViewEye{{0,0,3}}, ViewEye{{0,0,12}}};
  std::vector<int> levels;
  auto &ctx = session->context();
  ctx.observe(session->scene().resolve("L").get(), "level_changed",
              [&](const auto &e) { levels.push_back(std::any_cast<SFInt32>(e.value)); });
  const auto check = [&](std::size_t i, const char *def) {
    const auto frame = session->fullSnapshot(i);
    REQUIRE(frame.added.size() == 1);
    const auto *shape = session->scene().resolve(def).get();
    CHECK(session->extractor().item(frame.added.front()).path.back() == shape);
    CHECK(ctx.pickForView({{0,0,20}, {0,0,-1}}, i).node == shape);
  };
  REQUIRE(session->setViewVolumes(matrices, eyes));
  session->tick(0);
  check(0, "Near");
  check(1, "Far");
  std::swap(eyes[0], eyes[1]);
  REQUIRE(session->setViewVolumes(matrices, eyes));
  session->tick(1);
  check(1, "Mid");
  check(0, "Mid");
  check(1, "Mid");
  session->tick(1);
  check(1, "Near");
  check(0, "Far");
  CHECK(levels == std::vector<int>{2});
}

TEST_CASE("a default-constructed context picks the level a forced LOD has reached") {
  auto doc = x3d::sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LOD range='5 10' forceTransitions='true'>
        <Shape DEF='Near'><Box/></Shape>
        <Shape DEF='Mid'><Sphere/></Shape>
        <Shape DEF='Far'><Cone/></Shape>
      </LOD>
    </Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.bindSceneAuthorFields(doc.scene);
  ctx.buildSceneGraph(doc.scene);
  ctx.buildFrom(doc.scene);
  attachStandardRuntime(doc.scene, ctx);
  const auto pickedFrom = [&](float z, double now) {
    REQUIRE(ctx.setViewerWorldPose(Mat4::translation({0, 0, z})));
    ctx.tick(now);
    return ctx.pick({{0, 0, 20}, {0, 0, -1}}).node;
  };
  CHECK(pickedFrom(3, 0) == doc.scene.resolve("Near").get());
  CHECK(pickedFrom(12, 1) == doc.scene.resolve("Mid").get());
  CHECK(pickedFrom(12, 2) == doc.scene.resolve("Far").get());
}

// The walk that steps forced LODs enters only cached paths to them, so a path
// that appears later has to reach the cache.
TEST_CASE("forced LOD paths added or revealed after load still step one level") {
  auto session = RuntimeSession::create(x3d::sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <Viewpoint DEF='V' position='0 0 20'/>
      <Group DEF='Empty'/>
      <Switch DEF='S' whichChoice='-1'>
        <LOD DEF='L' range='5 10' forceTransitions='true'>
          <Shape DEF='Near'><Box/></Shape>
          <Shape DEF='Mid'><Sphere/></Shape>
          <Shape DEF='Far'><Cone/></Shape>
        </LOD>
      </Switch>
    </Scene></X3D>)"));
  auto &ctx = session->context();
  const auto node = [&](const char *def) { return session->scene().resolve(def); };
  const auto drawn = [&] {
    std::vector<std::string> names;
    const auto frame = session->fullSnapshot();
    for (const auto id : frame.added)
      names.push_back(session->extractor().item(id).path.back()->getDEF());
    std::sort(names.begin(), names.end());
    return names;
  };
  session->tick(0);
  CHECK(drawn().empty());
  // Revealed by a selection change, which keeps the cache.
  REQUIRE(ctx.writeField(node("S").get(), "whichChoice", std::any(SFInt32{0})) ==
          FieldWriteResult::Ok);
  session->tick(1);
  CHECK(drawn() == std::vector<std::string>{"Far"});
  // A second placement of the same LOD, added by a children write.
  auto placement = createX3DNode("Transform");
  setF(placement, "children", std::any(std::vector<std::shared_ptr<X3DNode>>{node("L")}));
  REQUIRE(ctx.writeField(node("Empty").get(), "children",
                         std::any(std::vector<std::shared_ptr<X3DNode>>{placement})) ==
          FieldWriteResult::Ok);
  session->tick(2);
  CHECK(drawn() == std::vector<std::string>{"Far", "Far"});
  REQUIRE(ctx.writeField(node("V").get(), "position", std::any(SFVec3f{0, 0, 1})) ==
          FieldWriteResult::Ok);
  session->tick(3);
  // Unforced selection would jump straight to Near.
  CHECK(drawn() == std::vector<std::string>{"Mid", "Mid"});
  session->tick(4);
  CHECK(drawn() == std::vector<std::string>{"Near", "Near"});
}

TEST_CASE("multiview: a new eye joins an independent layer mid-transition") {
  auto session = RuntimeSession::create(x3d::sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LayerSet order='1 2' activeLayer='1'>
        <Layer/>
        <Layer>
          <Viewpoint position='0 0 12'/>
          <Transform DEF='Parent'>
            <LOD range='5 10' forceTransitions='true'>
              <Shape DEF='Near'><Box/></Shape>
              <Shape DEF='Mid'><Sphere/></Shape>
              <Shape DEF='Far'><Cone/></Shape>
            </LOD>
          </Transform>
        </Layer>
      </LayerSet>
    </Scene></X3D>)"));
  session->tick(0);
  session->context().postEvent(session->scene().resolve("Parent").get(), "translation",
                               std::any(SFVec3f{0,0,11}));
  REQUIRE(session->setViewVolumes(std::array{Mat4::identity()}, std::array{ViewEye{{0,0,12}}}));
  session->tick(1);
  const auto frame = session->fullSnapshot(0);
  REQUIRE(frame.added.size() == 1);
  CHECK(session->extractor().item(frame.added[0]).path.back()->getDEF() == "Mid");
}

TEST_CASE("multiview: a navigation eye selects nested light and fog scopes only on its layer") {
  auto session = RuntimeSession::create(x3d::sdk::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <LayerSet order='1 2' activeLayer='1'>
        <Layer>
          <Billboard>
            <Transform translation='0 0 2'>
              <LOD range='3'>
                <Group>
                  <LocalFog visibilityRange='4'/>
                  <PointLight location='0 0 0'/>
                  <Shape DEF='Near'><Box/></Shape>
                </Group>
                <Shape DEF='Far'><Sphere/></Shape>
              </LOD>
            </Transform>
          </Billboard>
        </Layer>
        <Layer>
          <Viewpoint position='0 0 10'/>
          <LOD range='5'>
            <Group><PointLight/><Shape DEF='Hidden'><Box/></Shape></Group>
            <Shape DEF='HUD'><Box/></Shape>
          </LOD>
        </Layer>
      </LayerSet>
    </Scene></X3D>)"));
  const std::array volumes{Mat4::identity()};
  std::array eyes{ViewEye{{4,0,0}}};
  REQUIRE(session->setViewVolumes(volumes, eyes));
  session->tick(0);
  auto &ex = session->extractor();
  auto frame = ex.fullSnapshot(0);
  REQUIRE(frame.added.size() == 2);
  CHECK(ex.item(frame.added[0]).path.back()->getDEF() == "Near");
  CHECK(ex.item(frame.added[0]).localFog == 0);
  CHECK(ex.item(frame.added[1]).path.back()->getDEF() == "HUD");
  CHECK(ex.item(frame.added[1]).localFog == -1);
  REQUIRE(ex.snapshotLights().size() == 1);
  CHECK(ex.snapshotLights()[0].worldLocation.x == doctest::Approx(2));
  const Ray ray{{8,0,0}, {-1,0,0}};
  const auto hits = session->pickAll(ray, 2, 0);
  REQUIRE(hits.total == 1);
  CHECK(hits.hits[0].node->getDEF() == "Near");
  eyes[0].position.x = 8;
  REQUIRE(session->setViewVolumes(volumes, eyes));
  session->tick(1);
  const auto delta = ex.delta(0);
  REQUIRE(delta.added.size() == 1);
  CHECK(ex.item(delta.added.front()).path.back()->getDEF() == "Far");
  CHECK(ex.snapshotLocalFogs().empty());
  CHECK(ex.snapshotLights().empty());
}

TEST_CASE("view dependent: camera pose") {
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{1, 2, 3}));
  Scene scene; scene.addRootNode(vp);
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);     // binds the Viewpoint by default
  SFVec3f eye = ctx.cameraWorldPosition();
  CHECK((feq(eye.x, 1) && feq(eye.y, 2) && feq(eye.z, 3)));
}

// Billboard, axisOfRotation=(0,1,0): a camera on +X must rotate the billboard's
// local +Z to point toward the camera within the XZ plane.
TEST_CASE("view dependent: billboard axis") {
  Mat4 parent = Mat4::identity();
  SFVec3f cam{10, 0, 0};                 // viewer on +X
  Mat4 r = billboardLocalMatrix(parent, cam, SFVec3f{0, 1, 0}, SFVec3f{0, 1, 0});
  SFVec3f z = r.transformDirection(SFVec3f{0, 0, 1}); // rotated local +Z
  // +Z should point toward +X (the viewer), i.e. ~ (1,0,0).
  CHECK((feq(z.x, 1) && feq(z.y, 0) && feq(z.z, 0)));
}

// Billboard, axisOfRotation=(0,0,0): viewer-alignment. Camera on +Z keeps +Z
// pointing at the viewer and +Y aligned to the viewer up.
TEST_CASE("view dependent: billboard viewer align") {
  Mat4 parent = Mat4::identity();
  SFVec3f cam{0, 0, 5};
  Mat4 r = billboardLocalMatrix(parent, cam, SFVec3f{0, 1, 0}, SFVec3f{0, 0, 0});
  SFVec3f z = r.transformDirection(SFVec3f{0, 0, 1});
  SFVec3f y = r.transformDirection(SFVec3f{0, 1, 0});
  CHECK((feq(z.x, 0) && feq(z.y, 0) && feq(z.z, 1))); // +Z toward viewer
  CHECK((feq(y.x, 0) && feq(y.y, 1) && feq(y.z, 0))); // +Y up
}

TEST_CASE("view dependent: billboard in extractor") {
  auto bb = createX3DNode("Billboard");
  setF(bb, "axisOfRotation", std::any(SFVec3f{0, 1, 0}));
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(shape, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  // add shape as a child of bb
  for (auto &f : bb->fields())
    if (f.x3dName == "children" && f.set)
      f.set(*bb, std::any(std::vector<std::shared_ptr<X3DNode>>{shape}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{10, 0, 0})); // viewer on +X
  Scene scene; scene.addRootNode(vp); scene.addRootNode(bb);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  extract::SceneExtractor ex(ctx, scene);
  auto snap = ex.fullSnapshot();
  CHECK((!snap.added.empty()));
  const auto &item = ex.item(snap.added[0]);
  SFVec3f z = item.worldTransform.transformDirection(SFVec3f{0, 0, 1});
  CHECK((feq(z.x, 1) && feq(z.y, 0) && feq(z.z, 0))); // billboard faces +X viewer
}

// Billboard through PickSystem (via X3DExecutionContext::pick, which threads the
// live viewer pose). An elongated Box (depth 4 along local +Z, thin 1 along X)
// sits under a Billboard with axisOfRotation=(0,1,0); the camera is on +X. The
// billboard rotates local +Z toward +X, so the box's depth becomes its world-X
// extent (x in [-2,2], z in [-0.5,0.5]).
//
// A ray from (1.5,0,10) toward -Z misses the UN-rotated box (whose x in
// [-0.5,0.5]) but hits the view-rotated box (x in [-2,2]) on its front face at
// z=+0.5. This asserts pick resolves against the rotated geometry — it would
// fail if the billboard rotation were absent or applied to the wrong frame.
TEST_CASE("view dependent: billboard in pick") {
  auto bb = createX3DNode("Billboard");
  setF(bb, "axisOfRotation", std::any(SFVec3f{0, 1, 0}));
  auto shape = createX3DNode("Shape");
  auto box = createX3DNode("Box");
  setF(box, "size", std::any(SFVec3f{1, 1, 4})); // thin in X, deep in Z
  setF(shape, "geometry", std::any(std::static_pointer_cast<X3DNode>(box)));
  for (auto &f : bb->fields())
    if (f.x3dName == "children" && f.set)
      f.set(*bb, std::any(std::vector<std::shared_ptr<X3DNode>>{shape}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{10, 0, 0})); // viewer on +X
  Scene scene; scene.addRootNode(vp); scene.addRootNode(bb);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);

  // Control: same ray against the un-rotated box would miss (x=1.5 outside
  // [-0.5,0.5]); the rotation is what brings the depth into the X extent.
  auto hit = ctx.pick(Ray{{1.5f, 0, 10}, {0, 0, -1}});
  CHECK((hit.hit && hit.node == shape.get()));
  CHECK((feq(hit.point.x, 1.5f) && feq(hit.point.z, 0.5f))); // rotated front face

  // Sanity miss: beyond the rotated X extent (x=2.5 > 2).
  auto miss = ctx.pick(Ray{{2.5f, 0, 10}, {0, 0, -1}});
  CHECK((!miss.hit));
}

TEST_CASE("view dependent: LOD select") {
  // 2 ranges -> 3 levels. center default 0,0,0. ranges [5,10].
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{5.0f, 10.0f}));
  // three children: Shapes with Box, Sphere, Cone to tell them apart
  auto mk = [&](const char *g){ auto s=createX3DNode("Shape"); auto geo=createX3DNode(g);
    setF(s,"geometry",std::any(std::static_pointer_cast<X3DNode>(geo))); return s; };
  std::vector<std::shared_ptr<X3DNode>> kids{mk("Box"), mk("Sphere"), mk("Cone")};
  for (auto &f : lod->fields()) if (f.x3dName=="children" && f.set) f.set(*lod, std::any(kids));
  // L(d): d<5 -> level0 (Box); 5<=d<10 -> level1 (Sphere); d>=10 -> level2 (Cone)
  CHECK((lodSelectLevel(*lod, /*distToCenter=*/3.0f) == 0));
  CHECK((lodSelectLevel(*lod, 7.0f) == 1));
  CHECK((lodSelectLevel(*lod, 20.0f) == 2));
  // empty range -> level 0
  auto lod2 = createX3DNode("LOD");
  CHECK((lodSelectLevel(*lod2, 999.0f) == 0));
}

TEST_CASE("view dependent: LOD distance past the float-square range selects by real distance") {
  // A float square overflows above ~1.8e19; the distance must not become inf.
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{1e38f, 3e38f}));
  auto mk = [&](const char *g){ auto s=createX3DNode("Shape"); auto geo=createX3DNode(g);
    setF(s,"geometry",std::any(std::static_pointer_cast<X3DNode>(geo))); return s; };
  std::vector<std::shared_ptr<X3DNode>> kids{mk("Box"), mk("Sphere"), mk("Cone")};
  for (auto &f : lod->fields()) if (f.x3dName=="children" && f.set) f.set(*lod, std::any(kids));
  CHECK((lodDistance(SFVec3f{1e30f, 0, 0}, SFVec3f{0, 0, 0}) < 1e38));
  CHECK((lodSelectLevel(*lod, lodDistance(SFVec3f{1e30f, 0, 0}, SFVec3f{0, 0, 0})) == 0));
  CHECK((lodSelectLevel(*lod, lodDistance(SFVec3f{2e38f, 0, 0}, SFVec3f{0, 0, 0})) == 1));
  for (float d : {1e20f, 1e30f}) {
    Mat4 world = Mat4::identity();
    CHECK((traversedChild(*lod, world, SFVec3f{d, 0, 0}) == kids[0]));
  }
}

TEST_CASE("view dependent: LOD level changed") {
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{5.0f}));
  auto mk=[&](const char*g){auto s=createX3DNode("Shape");auto x=createX3DNode(g);
    setF(s,"geometry",std::any(std::static_pointer_cast<X3DNode>(x)));return s;};
  std::vector<std::shared_ptr<X3DNode>> kids{mk("Box"), mk("Sphere")};
  for (auto &f : lod->fields()) if (f.x3dName=="children"&&f.set) f.set(*lod,std::any(kids));
  auto vp = createX3DNode("Viewpoint");
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(lod.get(), ctx); ctx.addSystem(vds);
  // viewer near (default position 0,0,10 -> d=10 >=5 -> level 1)
  setF(vp, "position", std::any(SFVec3f{0,0,10}));
  int captured = -99;
  vds->setLevelChangedHook([&](X3DNode *n, int lvl){ if (n==lod.get()) captured = lvl; });
  ctx.tick(0.0);
  CHECK((captured == 1));                 // first eval announces level 1
  captured = -99;
  setF(vp, "position", std::any(SFVec3f{0,0,1})); // d=1 <5 -> level 0
  ctx.tick(1.0);
  CHECK((captured == 0));                 // level changed -> announced
}

TEST_CASE("view dependent: geo LOD levels") {
  auto lod = createX3DNode("GeoLOD");
  setF(lod, "geoOrigin", std::any(localGeoOrigin()));
  setF(lod, "range", std::any(SFFloat{10}));
  auto root = createX3DNode("Group");
  setF(lod, "rootNode", std::any(std::vector<std::shared_ptr<X3DNode>>{root}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 30}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>();
  vds->attach(lod.get(), ctx); ctx.addSystem(vds);
  ctx.tick(0.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(getF<std::vector<std::shared_ptr<X3DNode>>>(lod, "children").size() == 1);
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  ctx.tick(1.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(getF<std::vector<std::shared_ptr<X3DNode>>>(lod, "children").size() == 1);
}

TEST_CASE("GeoLOD URL tiles wait, switch, unload, and recurse") {
  auto shape = [] {
    auto box = createX3DNode("Box");
    auto item = createX3DNode("Shape");
    setF(item, "geometry", std::any(std::shared_ptr<X3DNode>(box)));
    return item;
  };
  auto lod = createX3DNode("GeoLOD");
  setF(lod, "geoOrigin", std::any(localGeoOrigin()));
  setF(lod, "range", std::any(SFFloat{10}));
  setF(lod, "rootUrl", std::any(MFString{"root"}));
  setF(lod, "child1Url", std::any(MFString{"one"}));
  setF(lod, "child2Url", std::any(MFString{"two"}));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 30}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  int twoAttempts = 0;
  int oneLoads = 0;
  std::shared_ptr<X3DNode> nestedLod;
  InlineResolver resolver = [&](const std::vector<std::string> &urls,
                                const std::string &) -> std::shared_ptr<Scene> {
    if (urls.empty()) return {};
    if (urls[0] == "two" && ++twoAttempts == 1) return {};
    auto tile = std::make_shared<Scene>();
    if (urls[0] == "one") {
      ++oneLoads;
      auto nested = createX3DNode("GeoLOD");
      setF(nested, "geoOrigin", std::any(localGeoOrigin()));
      setF(nested, "range", std::any(SFFloat{10}));
      setF(nested, "rootNode", std::any(MFNode{shape()}));
      setF(nested, "child1Url", std::any(MFString{"nested"}));
      nestedLod = nested;
      tile->addRootNode(nested);
    } else tile->addRootNode(shape());
    return tile;
  };
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachStandardRuntime(scene, ctx, nullptr, resolver);
  extract::SceneExtractor ex(ctx, scene);
  ctx.tick(0.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(getF<MFNode>(lod, "children").size() == 1);
  CHECK(ex.fullSnapshot().added.size() == 1);
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  ctx.tick(1.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(ex.fullSnapshot().added.size() == 1); // pending child never blanks root
  ctx.tick(2.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 1);
  CHECK(getF<MFNode>(lod, "children").size() == 2);
  CHECK(ex.fullSnapshot().added.size() == 2);
  ctx.tick(3.0); // nested GeoLOD's URL tile
  REQUIRE(nestedLod);
  CHECK(getF<SFInt32>(nestedLod, "level_changed") == 1);
  CHECK(getF<MFNode>(nestedLod, "children").size() == 1);
  CHECK(ex.fullSnapshot().added.size() == 2);
  setF(vp, "position", std::any(SFVec3f{0, 0, 30}));
  ctx.tick(4.0);
  CHECK(getF<SFInt32>(lod, "level_changed") == 0);
  CHECK(getF<MFNode>(lod, "children").size() == 1);
  CHECK(ex.fullSnapshot().added.size() == 1);
  setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  ctx.tick(5.0);
  CHECK(oneLoads == 2); // leaving range released the child tile
}

// An LOD measures viewer distance in its own frame, so a translated parent
// Transform moves it: LOD at world x = 100, viewer at the origin, range 10
// selects the far child.
TEST_CASE("view dependent: LOD under translated transform") {
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{10.0f}));
  std::vector<std::shared_ptr<X3DNode>> kids{createX3DNode("Shape"), createX3DNode("Shape")};
  for (auto &f : lod->fields()) if (f.x3dName == "children" && f.set) f.set(*lod, std::any(kids));
  auto tf = createX3DNode("Transform");
  setF(tf, "translation", std::any(SFVec3f{100, 0, 0}));
  for (auto &f : tf->fields()) if (f.x3dName == "children" && f.set)
    f.set(*tf, std::any(std::vector<std::shared_ptr<X3DNode>>{lod}));
  auto vp = createX3DNode("Viewpoint"); setF(vp, "position", std::any(SFVec3f{0, 0, 0}));
  Scene scene; scene.addRootNode(vp); scene.addRootNode(tf);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  attachViewDependent(scene, ctx);
  ctx.tick(0.0);
  CHECK(getF<SFInt32>(lod, "level_changed", SFInt32{-99}) == 1);
}

// (§23.4.3): level_changed must report the index of the child actually
// rendered. With 2 children but 3 range bins, a far viewer (raw level 2) clamps
// to child index 1.
TEST_CASE("view dependent: LOD level clamp") {
  auto lod = createX3DNode("LOD");
  setF(lod, "range", std::any(std::vector<float>{5.0f, 10.0f})); // bins -> raw levels 0,1,2
  std::vector<std::shared_ptr<X3DNode>> kids{createX3DNode("Shape"), createX3DNode("Shape")};
  for (auto &f : lod->fields()) if (f.x3dName == "children" && f.set) f.set(*lod, std::any(kids));
  auto vp = createX3DNode("Viewpoint");
  setF(vp, "position", std::any(SFVec3f{0, 0, 20})); // dist 20 >= 10 -> raw level 2
  Scene scene; scene.addRootNode(vp); scene.addRootNode(lod);
  X3DExecutionContext ctx; ctx.buildSceneGraph(scene);
  auto vds = std::make_shared<ViewDependentSystem>(); vds->attach(lod.get(), ctx); ctx.addSystem(vds);
  int announced = -99; vds->setLevelChangedHook([&](X3DNode *n, int l) { if (n == lod.get()) announced = l; });
  ctx.tick(0.0);
  CHECK((announced == 1)); // clamped to children.size()-1, not the raw bin 2
}

TEST_SUITE_END();
