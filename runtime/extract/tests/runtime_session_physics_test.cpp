#include "RuntimeSession.hpp"
#include "doctest/doctest.h"
#include "runtime_session_test_detail.hpp"
#include "../../physics/PhysicsSystem.hpp"
#include "x3d/nodes/RigidBody.hpp"

#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace x3d::runtime;
using namespace x3d::runtime::extract;
using namespace x3d::core;
using runtime_session_test_detail::kScene;

TEST_SUITE_BEGIN("runtime_session_physics");

namespace {
class UnitRecordingBackend : public PhysicsBackend {
public:
  MassProperties mass;
  SFVec3f force{}, torque{};
  WorldHandle createWorld(const SFVec3f &) override { return 1; }
  BodyHandle addBody(WorldHandle, const ShapeDesc &, const MassProperties &m,
      bool, const SFVec3f &, const SFRotation &, const SFVec3f &, const SFVec3f &) override {
    mass = m; return 1;
  }
  ConstraintHandle addConstraint(WorldHandle, const ConstraintDesc &) override { return 1; }
  void applyForce(WorldHandle, BodyHandle, const SFVec3f &f, const SFVec3f &t) override {
    force = f; torque = t;
  }
  void setGravityFactor(WorldHandle, BodyHandle, float) override {}
  void getBodyVelocity(WorldHandle, BodyHandle, SFVec3f &l, SFVec3f &a) const override {
    l = {}; a = {};
  }
  void step(WorldHandle, double) override {}
  void getBodyTransform(WorldHandle, BodyHandle, SFVec3f &p, SFRotation &o) const override {
    p = {}; o = {0,0,1,0};
  }
};
}

TEST_CASE("UNIT runtime: PhysicsSystem receives kilograms and newtons") {
  auto doc = x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'>
    <head><unit category='mass' name='g' conversionFactor='0.001'/>
    <unit category='force' name='scaledNewton' conversionFactor='2'/>
    <unit category='length' name='cm' conversionFactor='0.01'/></head>
    <Scene><RigidBodyCollection DEF='World' gravity='0 0 0'>
    <RigidBody containerField='bodies' mass='2000' forces='0 5 0' torques='0 0 100'>
    <CollidableShape containerField='geometry'><Shape containerField='shape'><Box size='100 100 100'/></Shape></CollidableShape>
    </RigidBody></RigidBodyCollection></Scene></X3D>)");
  X3DExecutionContext ctx;
  ctx.buildSceneGraph(doc.scene);
  auto backend = std::make_shared<UnitRecordingBackend>();
  PhysicsSystem physics(backend);
  physics.attach(doc.scene.resolve("World").get(), ctx);
  physics.step(0, ctx); physics.step(0.02, ctx);
  CHECK(backend->mass.mass == doctest::Approx(2));
  CHECK(backend->force.y == doctest::Approx(10));
  CHECK(backend->torque.z == doctest::Approx(2));
}

namespace {
// Counts steps; one dynamic body at a fixed pose.
class StepCountingBackend : public UnitRecordingBackend {
public:
  int steps = 0;
  double lastDt = 0;
  void step(WorldHandle, double dt) override { ++steps; lastDt = dt; }
};

class NodeCountingSystem : public System {
public:
  std::vector<std::string> *log;
  std::string name;
  int nodes = 0;
  NodeCountingSystem(std::vector<std::string> *l, std::string n) : log(l), name(std::move(n)) {}
  void attach(X3DNode *, X3DExecutionContext &) override { ++nodes; }
  void update(double, X3DExecutionContext &) override { log->push_back(name); }
};

const char *kPhysicsScene = R"(<X3D profile='Full' version='4.0'><Scene>
  <Transform DEF='Visual'><Shape><Box/></Shape></Transform>
  <RigidBodyCollection DEF='World'>
    <RigidBody DEF='Body' containerField='bodies'>
      <CollidableShape DEF='Coll' containerField='geometry'><Shape containerField='shape'><Box/></Shape></CollidableShape>
    </RigidBody>
  </RigidBodyCollection>
  <CollisionSensor><CollisionCollection containerField='collider'>
    <CollidableShape USE='Coll' containerField='collidables'/>
  </CollisionCollection></CollisionSensor>
</Scene></X3D>)";
} // namespace

TEST_CASE("Physics session: SessionOptions::physics attaches and steps on the configured clock") {
  auto backend = std::make_shared<StepCountingBackend>();
  SessionOptions options;
  options.physics.backend = backend;
  options.physics.fixedStep = 1.0 / 240;
  auto s = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), options);
  REQUIRE(s->physics());
  CHECK(s->physics()->bodyCount() == 1);
  CHECK(s->physics()->fixedStep() == doctest::Approx(1.0 / 240));
  s->tick(0);
  s->tick(1.0 / 60);
  CHECK(s->physics()->lastSubstepCount() == 4);
  CHECK(backend->steps == 4);
  CHECK(backend->lastDt == doctest::Approx(1.0 / 240));
  const auto *body = dynamic_cast<const x3d::nodes::RigidBody *>(s->scene().resolve("Body").get());
  REQUIRE(body);
  CHECK(s->physics()->bodyState(*body).has_value());
  CHECK_FALSE(s->physics()->bodyState(x3d::nodes::RigidBody{}).has_value());

  // maxSubsteps caps a long tick; maxFrame caps the time it integrates.
  SessionOptions capped;
  capped.physics.backend = std::make_shared<StepCountingBackend>();
  capped.physics.maxSubsteps = 2;
  auto c = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), capped);
  c->tick(0);
  c->tick(0.2);
  CHECK(c->physics()->lastSubstepCount() == 2);
  SessionOptions framed;
  framed.physics.backend = std::make_shared<StepCountingBackend>();
  framed.physics.maxFrame = 0.06;
  auto f = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), framed);
  f->tick(0);
  f->tick(10);
  CHECK(f->physics()->lastSubstepCount() == 3);

  SessionOptions bad;
  bad.physics.backend = std::make_shared<StepCountingBackend>();
  bad.physics.fixedStep = 0;
  CHECK_THROWS_AS((void)RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), bad),
                  std::invalid_argument);

  CHECK_FALSE(RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene))->physics());
  SessionOptions noBodies;
  noBodies.physics.backend = std::make_shared<StepCountingBackend>();
  // Attached without a collection too: one can join the scene later.
  CHECK(RuntimeSession::create(x3d::codec::parseDocument(kScene), noBodies)->physics());
}

TEST_CASE("Physics session: host systems attach to every node and tick last, in order") {
  std::vector<std::string> log;
  auto first = std::make_shared<NodeCountingSystem>(&log, "first");
  auto second = std::make_shared<NodeCountingSystem>(&log, "second");
  SessionOptions options;
  options.systems = {first, nullptr, second};
  auto s = RuntimeSession::create(x3d::codec::parseDocument(kScene), options);
  CHECK(first->nodes > 0);
  CHECK(first->nodes == second->nodes);
  s->tick(0);
  REQUIRE(log.size() >= 2);
  CHECK(log[0] == "first");
  CHECK(log[1] == "second");
}

TEST_CASE("Physics session: collision geometry is not rendered unless proxies are asked for") {
  auto plain = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene));
  const auto frame = plain->fullSnapshot();
  REQUIRE(frame.added.size() == 1);
  CHECK(plain->extractor().item(frame.added[0]).role == RenderItem::Role::Visual);

  SessionOptions options;
  options.meshOptions.emitCollisionProxies = true;
  auto debug = RuntimeSession::create(x3d::codec::parseDocument(kPhysicsScene), options);
  const auto all = debug->fullSnapshot();
  int visual = 0, proxies = 0;
  for (auto id : all.added)
    (debug->extractor().item(id).role == RenderItem::Role::Visual ? visual : proxies)++;
  CHECK(visual == 1);
  CHECK(proxies == 2); // under the RigidBody and under the CollisionSensor's collider

  // A CollidableShape placed in the transformation hierarchy draws (§37.4.3).
  auto placed = RuntimeSession::create(x3d::codec::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform><CollidableShape><Shape containerField='shape'><Sphere/></Shape></CollidableShape></Transform>
    </Scene></X3D>)"));
  const auto placedFrame = placed->fullSnapshot();
  REQUIRE(placedFrame.added.size() == 1);
  CHECK(placed->extractor().item(placedFrame.added[0]).role == RenderItem::Role::Visual);
}

TEST_SUITE_END();
