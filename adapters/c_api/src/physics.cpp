#include "c_api_internal.hpp"

#include "PhysicsSystem.hpp"
#include "x3d/nodes/RigidBody.hpp"

#include <cmath>

#if defined(X3D_HAVE_PHYSICS)
#include "x3d/physics.hpp"

namespace x3d::c_api {

void configurePhysics(sdk::SessionOptions &options, const x3d_session_options &opts) {
  if (opts.disable_physics) return;
  const auto seconds = [](double &target, double value) {
    require(std::isfinite(value) && value >= 0, X3D_ERR_ARGUMENT,
            "physics times must be finite and not negative");
    if (value > 0) target = value;
  };
  seconds(options.physics.fixedStep, opts.physics_fixed_step);
  seconds(options.physics.maxFrame, opts.physics_max_frame);
  // The engine integrates in float: a huge step ends in poses that are not finite.
  require(options.physics.fixedStep <= 1, X3D_ERR_ARGUMENT, "physics_fixed_step is more than 1 second");
  limit(options.physics.maxSubsteps, opts.physics_max_substeps);
  require(opts.physics_max_bodies <= 400000, X3D_ERR_ARGUMENT,
          "physics_max_bodies is more than 400000");
  require(opts.physics_worker_threads <= 256, X3D_ERR_ARGUMENT,
          "physics_worker_threads is more than 256");
  sdk::JoltOptions jolt;
  limit(jolt.maxBodiesPerWorld, opts.physics_max_bodies);
  jolt.workerThreads = opts.physics_worker_threads;
  options.physics.backend = sdk::makeJoltBackend(jolt);
}

} // namespace x3d::c_api
#endif

using namespace x3d::c_api;

const char *x3d::c_api::physicsBackendName() noexcept {
#if defined(X3D_HAVE_PHYSICS)
  return "jolt";
#else
  return nullptr;
#endif
}

extern "C" {

x3d_status x3d_session_body_state(const x3d_session *pointer, const x3d_node *handle,
                                  x3d_body_state *out, size_t size) {
  return fill(out, size, [&](auto &result) {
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
