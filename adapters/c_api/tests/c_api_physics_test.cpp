#include "doctest/doctest.h"
#include "c_api_test.h"

#include <cmath>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("c_api_physics");

namespace {

void checkRigidBodyMotion(const x3d_session_options *options, bool enabled) {
  const char xml[] = R"(<X3D version='4.0' profile='Full'><Scene>
    <Transform DEF='BallPose' translation='0 3 0'><Shape><Sphere radius='0.5'/></Shape></Transform>
    <RigidBodyCollection>
      <RigidBody containerField='bodies' fixed='true' position='0 -0.5 0'>
        <CollidableShape containerField='geometry'>
          <Shape containerField='shape'><Box size='20 1 20'/></Shape>
        </CollidableShape>
      </RigidBody>
      <RigidBody DEF='Ball' containerField='bodies' position='0 3 0'>
        <CollidableShape containerField='geometry'>
          <Shape containerField='shape'><Sphere radius='0.5'/></Shape>
        </CollidableShape>
      </RigidBody>
    </RigidBodyCollection>
    <ROUTE fromNode='Ball' fromField='position' toNode='BallPose' toField='translation'/>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  if (options)
    REQUIRE(x3d_session_create(&doc, options, &session) == X3D_OK);
  else
    REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "BallPose", &node) == X3D_OK);
  const auto height = [&] {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, node, "translation", &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFVEC3F);
    const float y = static_cast<const float *>(view.data)[1];
    x3d_field_value_free(value);
    return y;
  };

  const x3d_node *ball = nullptr;
  REQUIRE(x3d_session_find_def(session, "Ball", &ball) == X3D_OK);
  x3d_body_state state{};
  CHECK(x3d_session_body_state(session, node, &state, sizeof state) == X3D_ERR_TYPE);

  CHECK(height() == 3.0f);
  for (int frame = 0; frame <= 20; ++frame)
    REQUIRE(x3d_session_tick(session, frame / 60.0) == X3D_OK);
  if (enabled) {
    CHECK(height() < 2.8f);
    CHECK(height() > 1.0f);
    // The engine's state matches the routed position and is still falling.
    REQUIRE(x3d_session_body_state(session, ball, &state, sizeof state) == X3D_OK);
    CHECK(state.position[1] == doctest::Approx(height()));
    CHECK(state.linear_velocity[1] < -1.0f);
    CHECK(state.awake == 1);
  } else {
    CHECK(height() == 3.0f);
    CHECK(x3d_session_body_state(session, ball, &state, sizeof state) == X3D_ERR_NOT_FOUND);
  }
  for (int frame = 21; frame <= 180; ++frame)
    REQUIRE(x3d_session_tick(session, frame / 60.0) == X3D_OK);
  // The floor's top is at y=0, so the center of the resting sphere is at y=0.5.
  const float expected = enabled ? 0.5f : 3.0f;
  CHECK(height() == doctest::Approx(expected).epsilon(0.02));
  for (int frame = 181; frame <= 240; ++frame)
    REQUIRE(x3d_session_tick(session, frame / 60.0) == X3D_OK);
  CHECK(height() == doctest::Approx(expected).epsilon(0.02));
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

} // namespace

TEST_CASE("C API: rigid-body physics runs by default when available") {
#if defined(X3D_HAVE_PHYSICS)
  REQUIRE(x3d_test_build().physics_backend != nullptr);
  CHECK(std::string(x3d_test_build().physics_backend) == "jolt");
  constexpr bool enabled = true;
#else
  CHECK(x3d_test_build().physics_backend == nullptr);
  constexpr bool enabled = false;
#endif
  x3d_session_options options{};
  SUBCASE("no options") {
    checkRigidBodyMotion(nullptr, enabled);
  }
  SUBCASE("zero-initialized options") {
    options.struct_size = sizeof options;
    checkRigidBodyMotion(&options, enabled);
  }
  SUBCASE("older options end before disable_physics") {
    options.struct_size = offsetof(x3d_session_options, disable_physics);
    options.disable_physics = 1;
    checkRigidBodyMotion(&options, enabled);
  }
}

TEST_CASE("C API: rigid-body physics can be disabled per session") {
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.disable_physics = 1;
  checkRigidBodyMotion(&options, false);
}

namespace {

constexpr const char *kDrop = R"(<X3D version='4.0' profile='Full'><Scene>
  <Group DEF='Root'/>
  <Transform DEF='Visual'><Shape><Sphere radius='0.5'/></Shape></Transform>
  <RigidBodyCollection DEF='World' autoDisable='true' disableTime='0.2'>
    <RigidBody DEF='Floor' containerField='bodies' fixed='true' position='0 -0.5 0'>
      <CollidableShape DEF='FloorShape' containerField='geometry'>
        <Shape containerField='shape'><Box size='20 1 20'/></Shape>
      </CollidableShape>
    </RigidBody>
    <RigidBody DEF='Ball' containerField='bodies' position='0 2 0' mass='2' autoDisable='true'>
      <CollidableShape containerField='geometry'>
        <Shape containerField='shape'><Sphere radius='0.5'/></Shape>
      </CollidableShape>
    </RigidBody>
  </RigidBodyCollection>
</Scene></X3D>)";

struct Drop {
  explicit Drop(bool report, bool physics = true) {
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.report_contacts = report;
    options.disable_physics = !physics;
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(kDrop, std::char_traits<char>::length(kDrop), X3D_ENCODING_AUTO, nullptr,
                          nullptr, nullptr, &doc) == X3D_OK);
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  }
  ~Drop() { x3d_session_destroy(session); }
  const x3d_node *find(const char *def) const {
    const x3d_node *node = nullptr;
    REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
    return node;
  }
  std::vector<x3d_contact_data> tick(double now) {
    REQUIRE(x3d_session_tick(session, now) == X3D_OK);
    size_t count = 0;
    REQUIRE(x3d_session_contact_count(session, &count) == X3D_OK);
    std::vector<x3d_contact_data> contacts(count);
    for (size_t i = 0; i < count; ++i)
      REQUIRE(x3d_session_contact_at(session, i, &contacts[i], sizeof contacts[i]) == X3D_OK);
    x3d_contact_data past{};
    CHECK(x3d_session_contact_at(session, count, &past, sizeof past) == X3D_ERR_NOT_FOUND);
    return contacts;
  }
  x3d_session *session = nullptr;
};

} // namespace

TEST_CASE("C API: contacts are reported only where the session asked for them") {
  size_t count = 7;
  Drop silent(false);
  CHECK(x3d_session_contact_count(silent.session, &count) == X3D_ERR_UNSUPPORTED);
  Drop still(true, false);
  CHECK(x3d_session_contact_count(still.session, &count) == X3D_ERR_UNSUPPORTED);
}

#if defined(X3D_HAVE_PHYSICS)
TEST_CASE("C API: a landing body reports who it hit and how hard") {
  Drop drop(true);
  const x3d_node *ball = drop.find("Ball"), *floor = drop.find("Floor");
  // 1.5 m of free fall, with ticks at twice the step rate: every other tick takes no step.
  int began = 0, frame = 0;
  float fallSpeed = 0;
  x3d_contact_data landing{};
  for (; frame <= 180 && !began; ++frame) {
    x3d_body_state state{};
    REQUIRE(x3d_session_body_state(drop.session, ball, &state, sizeof state) == X3D_OK);
    fallSpeed = -state.linear_velocity[1];
    for (const auto &contact : drop.tick(frame / 120.0)) {
      CHECK(contact.phase == X3D_CONTACT_PHASE_BEGAN);
      landing = contact;
      ++began;
    }
  }
  REQUIRE(began == 1);
  const int ballAt = landing.bodies[0] == ball ? 0 : 1;
  CHECK(landing.bodies[ballAt] == ball);
  CHECK(landing.bodies[1 - ballAt] == floor);
  CHECK(landing.shapes[1 - ballAt] == drop.find("FloorShape"));
  CHECK(landing.shapes[ballAt] != nullptr);
  CHECK(landing.normal[1] == doctest::Approx(ballAt == 0 ? -1.0f : 1.0f));
  CHECK(landing.point[1] == doctest::Approx(0.0f).epsilon(0.1));
  CHECK(fallSpeed == doctest::Approx(std::sqrt(2 * 9.8f * 1.5f)).epsilon(0.05));
  CHECK(landing.approach_speed == doctest::Approx(fallSpeed).epsilon(0.05));

  // The landing's impulse, however many steps it takes, is the momentum lost.
  float impulse = landing.impulse;
  int steps = 1;
  for (int last = frame + 20; frame <= last; ++frame) {
    const auto contacts = drop.tick(frame / 120.0);
    REQUIRE(contacts.size() == 1);
    CHECK(contacts[0].phase == X3D_CONTACT_PHASE_TOUCHING);
    impulse += contacts[0].impulse;
    if (contacts[0].impulse > 0) ++steps;
  }
  CHECK(impulse == doctest::Approx(2 * fallSpeed + 2 * 9.8f * steps / 60.0f).epsilon(0.05));

  // At rest it holds the weight, and a sleeping body still touches.
  for (int last = frame + 120; frame <= last; ++frame) drop.tick(frame / 120.0);
  x3d_body_state state{};
  REQUIRE(x3d_session_body_state(drop.session, ball, &state, sizeof state) == X3D_OK);
  CHECK(state.awake == 0);
  auto contacts = drop.tick(frame / 120.0);
  REQUIRE(contacts.size() == 1);
  CHECK(contacts[0].phase == X3D_CONTACT_PHASE_TOUCHING);
  CHECK(contacts[0].impulse == 0.0f);

  // The body leaves the scene: its contact ends, under the handle the host knows.
  REQUIRE(x3d_session_remove(drop.session, drop.find("World"), "bodies", 1) == X3D_OK);
  int ended = 0;
  for (int last = frame + 4; ++frame <= last;)
    for (const auto &contact : drop.tick(frame / 120.0)) {
      if (contact.phase != X3D_CONTACT_PHASE_ENDED) continue;
      ++ended;
      CHECK((contact.bodies[0] == ball || contact.bodies[1] == ball));
      const x3d_node *shape = contact.shapes[contact.bodies[0] == ball ? 0 : 1];
      size_t fields = 0;
      CHECK(x3d_session_field_count(drop.session, shape, &fields) == X3D_ERR_DETACHED);
      CHECK(x3d_session_body_state(drop.session, ball, &state, sizeof state) == X3D_ERR_DETACHED);
    }
  CHECK(ended == 1);
  CHECK(drop.tick((frame + 1) / 120.0).empty());
}

TEST_CASE("C API: a ROUTE added at run time keeps a Transform on its body") {
  Drop drop(true);
  const x3d_node *ball = drop.find("Ball"), *visual = drop.find("Visual");
  REQUIRE(x3d_session_add_route(drop.session, ball, "position", visual, "translation") == X3D_OK);
  REQUIRE(x3d_session_add_route(drop.session, ball, "orientation", visual, "rotation") == X3D_OK);
  for (int frame = 0; frame <= 30; ++frame) REQUIRE(x3d_session_tick(drop.session, frame / 60.0) == X3D_OK);
  x3d_body_state state{};
  REQUIRE(x3d_session_body_state(drop.session, ball, &state, sizeof state) == X3D_OK);
  CHECK(state.position[1] < 1.5f);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(drop.session, visual, "translation", &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  CHECK(static_cast<const float *>(view.data)[1] == state.position[1]);
  x3d_field_value_free(value);
}
#endif

TEST_SUITE_END();
