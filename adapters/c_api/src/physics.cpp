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
  options.physics.reportContacts = opts.report_contacts != 0;
  sdk::JoltOptions jolt;
  limit(jolt.maxBodiesPerWorld, opts.physics_max_bodies);
  jolt.workerThreads = opts.physics_worker_threads;
  options.physics.backend = sdk::makeJoltBackend(jolt);
}

} // namespace x3d::c_api
#endif

using namespace x3d::c_api;

namespace {

const std::vector<x3d::runtime::BodyContact> &contactsOf(const x3d_session &session) {
  const auto &physics = session.runtime->physics();
  require(physics && physics->reportsContacts(), X3D_ERR_UNSUPPORTED,
          "the session has no physics or was created without report_contacts");
  return physics->contacts();
}

x3d_contact_phase phaseOf(x3d::runtime::BodyContact::Phase phase) {
  using Phase = x3d::runtime::BodyContact::Phase;
  switch (phase) {
  case Phase::Began: return X3D_CONTACT_PHASE_BEGAN;
  case Phase::Touching: return X3D_CONTACT_PHASE_TOUCHING;
  case Phase::Ended: return X3D_CONTACT_PHASE_ENDED;
  }
  return X3D_CONTACT_PHASE_TOUCHING;
}

} // namespace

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

x3d_status x3d_session_contact_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] { output(out) = contactsOf(checkedSession(pointer)).size(); });
}

x3d_status x3d_session_contact_at(const x3d_session *pointer, size_t index, x3d_contact_data *out,
                                  size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &session = checkedSession(pointer);
    const auto &contacts = contactsOf(session);
    require(index < contacts.size(), X3D_ERR_NOT_FOUND, "no such contact");
    const auto &contact = contacts[index];
    const auto handle = [&](const std::shared_ptr<sdk::X3DNode> &node, sdk::NodeId id) {
      return node ? handleFor(session, id, node.get()) : nullptr;
    };
    result.bodies[0] = handle(contact.body1, contact.ids[0]);
    result.bodies[1] = handle(contact.body2, contact.ids[1]);
    result.shapes[0] = handle(contact.geometry1, contact.ids[2]);
    result.shapes[1] = handle(contact.geometry2, contact.ids[3]);
    result.phase = phaseOf(contact.phase);
    copy3(result.point, contact.position);
    copy3(result.normal, contact.normal);
    result.depth = contact.depth;
    result.impulse = contact.impulse;
    result.approach_speed = contact.approachSpeed;
  });
}

} // extern "C"
