#include "doctest/doctest.h"
// An authored TimeSensor -> Interpolator -> Transform chain animates on tick.
#include "ParticleSystemSim.hpp"
#include "X3DParse.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/BooleanToggle.hpp"
#include "x3d/nodes/Transform.hpp"

#include <cmath>
#include <memory>

using namespace x3d::core;
using namespace x3d::nodes;
using namespace x3d::runtime;

TEST_CASE("standard runtime: TimeSensor drives an interpolator into a Transform") {
  // TimeSensor drives a PositionInterpolator that translates a Transform 0→10 in x.
  const char *xml =
      "<X3D profile='Interactive'><Scene>"
      "<TimeSensor DEF='TS' cycleInterval='4' loop='true'/>"
      "<PositionInterpolator DEF='PI' key='0 1' keyValue='0 0 0 10 0 0'/>"
      "<Transform DEF='T'><Shape><Box/></Shape></Transform>"
      "<ROUTE fromNode='TS' fromField='fraction_changed' toNode='PI' toField='set_fraction'/>"
      "<ROUTE fromNode='PI' fromField='value_changed' toNode='T' toField='translation'/>"
      "</Scene></X3D>";

  auto doc = x3d::codec::parseDocument(xml);
  Scene &scene = doc.getScene();
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  BridgeResult bridge = ctx.buildFrom(scene);
  CHECK_MESSAGE((bridge.ok()), ("ROUTEs wired (TimeSensor→interp→Transform)"));

  attachStandardRuntime(scene, ctx);

  // Find the Transform (a root-level sibling in this scene).
  Transform *t = nullptr;
  for (auto &r : scene.rootNodes)
    if (auto *p = dynamic_cast<Transform *>(r.get())) t = p;
  CHECK_MESSAGE((t != nullptr), ("found the Transform node"));
  if (!t) { CHECK(false); return; }

  const float x0 = t->getTranslation().x;
  CHECK_MESSAGE((std::fabs(x0) < 1e-6f), ("translation starts at 0"));

  // Tick across the cycle; TimeSensor.fraction_changed should drive the interp,
  // whose value_changed routes into the Transform's translation.
  ctx.tick(0.0);
  for (double now = 0.5; now <= 2.0; now += 0.5) ctx.tick(now);

  const float x2 = t->getTranslation().x;
  CHECK_MESSAGE((x2 > 1.0f), ("standard runtime animates: TimeSensor→PositionInterpolator→Transform.translation"));
}

TEST_CASE("standard runtime attaches event utilities in the scene and on insertion") {
  struct DerivedToggle : BooleanToggle {
    std::string nodeTypeName() const override { return "DerivedToggle"; }
  };

  auto doc = x3d::codec::parseDocument(
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Shape><Box/></Shape><BooleanToggle DEF='Toggle'/>"
      "</Scene></X3D>");
  Scene &scene = doc.getScene();
  const auto authored = std::dynamic_pointer_cast<BooleanToggle>(scene.resolve("Toggle"));
  REQUIRE(authored);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  REQUIRE(ctx.buildFrom(scene).ok());
  attachStandardRuntime(scene, ctx);
  authored->onSet_boolean(true);
  CHECK(authored->getToggle());

  const auto inserted = std::make_shared<DerivedToggle>();
  REQUIRE(ctx.addRootNode(scene, inserted));
  inserted->onSet_boolean(true);
  CHECK(inserted->getToggle());
}

TEST_CASE("particle pick meshes follow geometry writes after a system is added") {
  auto doc = x3d::codec::parseDocument("<X3D profile='Full' version='4.0'><Scene/></X3D>");
  auto particleDoc = x3d::codec::parseDocument(R"(
    <X3D profile='Full' version='4.0'><Scene>
      <ParticleSystem DEF='P' geometryType='GEOMETRY' maxParticles='4'
                      particleLifetime='4' lifetimeVariation='0'>
        <PointEmitter speed='0'/>
        <IndexedFaceSet DEF='Mesh' containerField='geometry' coordIndex='0 1 2 -1'>
          <Coordinate DEF='Points' point='0 0 0, 0 1 0, 0 0 1, 2 0 0, 2 1 0, 2 0 1'/>
        </IndexedFaceSet>
      </ParticleSystem>
    </Scene></X3D>)");
  auto &scene = doc.getScene();
  auto &particleScene = particleDoc.getScene();
  const auto particle = particleScene.resolve("P");
  const auto geometry = particleScene.resolve("Mesh");
  const auto points = particleScene.resolve("Points");
  REQUIRE(particle);
  REQUIRE(geometry);
  REQUIRE(points);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  REQUIRE(ctx.buildFrom(scene).ok());
  const auto sim = attachParticleSystems(scene, ctx);
  REQUIRE(ctx.addRootNode(scene, particle));

  ctx.tick(0.0);
  ctx.tick(1.25);
  const auto checkMeshX = [&](float x) {
    const auto mesh = sim->pickMesh(particle.get());
    REQUIRE(mesh);
    REQUIRE_FALSE(mesh->positions.empty());
    for (const auto &position : mesh->positions) CHECK(position.x == x);
  };

  checkMeshX(0.0f);
  REQUIRE(ctx.writeField(geometry.get(), "set_coordIndex", MFInt32{3, 4, 5, -1}) ==
          FieldWriteResult::Ok);
  checkMeshX(2.0f);
  REQUIRE(ctx.writeField(points.get(), "point",
                         MFVec3f{{0, 0, 0}, {0, 1, 0}, {0, 0, 1},
                                 {4, 0, 0}, {4, 1, 0}, {4, 0, 1}}) == FieldWriteResult::Ok);
  checkMeshX(4.0f);

  REQUIRE(ctx.removeRootNode(scene, particle.get()));
  REQUIRE(ctx.addRootNode(scene, particle));
  ctx.tick(2.5);
  ctx.tick(3.75);
  checkMeshX(4.0f);
  REQUIRE(ctx.writeField(geometry.get(), "set_coordIndex", MFInt32{0, 1, 2, -1}) ==
          FieldWriteResult::Ok);
  checkMeshX(0.0f);
}

TEST_CASE("scene setup preserves shared nodes and identity-unit fields during attachment") {
  auto root = std::make_shared<Transform>();
  auto branch = std::make_shared<Transform>();
  auto toggle = std::make_shared<BooleanToggle>();
  root->setChildren({toggle, branch});
  SUBCASE("two paths share a leaf") { branch->setChildren({toggle}); }
  SUBCASE("a back-edge precedes the shared leaf") { branch->setChildren({root, toggle}); }
  root->setTranslation({2, 0, 0});

  Scene scene;
  scene.addRootNode(root);
  scene.authoredScalarFields.record(root, "translation");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  REQUIRE((root->getChildren() == MFNode{toggle, branch}));
  CHECK(scene.normalizedUnitFields.contains(root, "translation"));
  REQUIRE(branch->getChildren() == MFNode{toggle});
  CHECK(ctx.sceneNodes().size() == 3);
  CHECK(ctx.sceneNodeRef(toggle.get()) == toggle);
  scene.sourceUnits.push_back({"length", "centimeter", 0.01});
  branch->setTranslation({100, 0, 0});
  scene.authoredScalarFields.record(branch, "translation");
  REQUIRE(ctx.buildFrom(scene).ok());
  CHECK(root->getTranslation().x == 2);
  CHECK(branch->getTranslation().x == 1);
  attachStandardRuntime(scene, ctx);
  toggle->onSet_boolean(true);
  CHECK(toggle->getToggle());
}

TEST_CASE("initial spatial indices follow a subtree that acquires and loses a second parent") {
  auto doc = x3d::codec::parseDocument(R"(
    <X3D profile='Immersive' version='4.0'><Scene>
      <Transform DEF='A' translation='5 0 0'><Group><Transform DEF='Branch' translation='2 0 0'>
        <Shape DEF='Shape'><Box/></Shape></Transform></Group></Transform>
      <Transform DEF='B' translation='20 0 0'/>
    </Scene></X3D>)");
  auto &scene = doc.getScene();
  const auto a = scene.resolve("A"), b = scene.resolve("B");
  const auto branch = scene.resolve("Branch"), shape = scene.resolve("Shape");
  REQUIRE(a);
  REQUIRE(b);
  REQUIRE(branch);
  REQUIRE(shape);

  X3DExecutionContext ctx;
  ctx.buildSceneGraph(scene);
  // A low-level caller may author another identity-unit field before bridging.
  scene.authoredScalarFields.record(branch, "center");
  REQUIRE(ctx.buildFrom(scene).ok());
  CHECK(scene.normalizedUnitFields.contains(branch, "center"));
  CHECK(ctx.worldTransform(shape.get()).m[12] == 7);
  CHECK(ctx.worldBounds(a.get()).min.x == 6);
  CHECK(ctx.worldBounds(b.get()).empty);

  REQUIRE(ctx.writeField(b.get(), "children", MFNode{branch}) == FieldWriteResult::Ok);
  ctx.tick(0);
  CHECK(ctx.worldBounds(b.get()).min.x == 21);
  CHECK(ctx.worldTransform(shape.get()).m[12] == 7);

  REQUIRE(ctx.writeField(a.get(), "children", MFNode{}) == FieldWriteResult::Ok);
  ctx.tick(1);
  CHECK(ctx.worldBounds(a.get()).empty);
  CHECK(ctx.worldTransform(shape.get()).m[12] == 22);
  CHECK(ctx.worldBounds(shape.get()).min.x == 21);
}
