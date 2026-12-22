#include "doctest/doctest.h"
#include "c_api_test.h"

#include <string>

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

TEST_SUITE_END();
