#include "c_api_internal.hpp"

#include "PhysicsSystem.hpp"
#include "x3d/nodes/RigidBody.hpp"

#if defined(X3D_HAVE_PHYSICS)
#include "x3d/physics.hpp"

namespace x3d::c_api {

void configurePhysics(sdk::SessionOptions &options, const x3d_session_options *opts) {
  if (!hasOption(opts, offsetof(x3d_session_options, disable_physics), sizeof(uint8_t)) ||
      !opts->disable_physics)
    options.physics.backend = sdk::makeJoltBackend();
}

} // namespace x3d::c_api
#endif

extern "C" {

const char *x3d_physics_backend(void) {
#if defined(X3D_HAVE_PHYSICS)
  return "jolt";
#else
  return nullptr;
#endif
}

x3d_status x3d_session_body_state(const x3d_session *pointer, const x3d_node *handle,
                                  x3d_body_state *out) {
  return x3d::c_api::boundary([&] {
    using namespace x3d::c_api;
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    const auto *body = dynamic_cast<const x3d::nodes::RigidBody *>(node.get());
    require(body, X3D_ERR_TYPE, "node is not a RigidBody");
    const auto &physics = session.runtime->physics();
    const auto state = physics ? physics->bodyState(*body) : std::nullopt;
    require(state.has_value(), X3D_ERR_NOT_FOUND, "the physics engine does not simulate the body");
    copy3(result.position, state->position);
    const auto &o = state->orientation;
    result.orientation[0] = o.x;
    result.orientation[1] = o.y;
    result.orientation[2] = o.z;
    result.orientation[3] = o.angle;
    copy3(result.linear_velocity, state->linearVelocity);
    copy3(result.angular_velocity, state->angularVelocity);
    result.awake = state->awake ? 1 : 0;
  });
}

} // extern "C"
