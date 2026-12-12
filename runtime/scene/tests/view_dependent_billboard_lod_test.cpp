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

using namespace x3d::runtime;
using namespace x3d::core;
using namespace x3d::nodes;
using x3d::test::feq;
using x3d::test::setF;
using x3d::test::view_dependent_detail::getF;
using x3d::test::view_dependent_detail::localGeoOrigin;

TEST_SUITE_BEGIN("view_dependent_billboard_lod");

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
