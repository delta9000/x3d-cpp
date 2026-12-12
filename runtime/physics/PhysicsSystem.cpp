#include "PhysicsSystem.hpp"

#include "ContactSolver.hpp"
#include "Interpolation.hpp"
#include "JointDriver.hpp"
#include "MeshBuilder.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"

#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "x3d/nodes/Contact.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/X3DNBodyCollidableNode.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>

namespace x3d::runtime {

PhysicsSystem::PhysicsSystem(std::shared_ptr<PhysicsBackend> backend)
    : PhysicsSystem(PhysicsOptions{std::move(backend)}) {}

PhysicsSystem::PhysicsSystem(PhysicsOptions options)
    : backend_(std::move(options.backend)), fixedStep_(options.fixedStep),
      maxSubsteps_(options.maxSubsteps), maxFrame_(options.maxFrame) {
  if (!(fixedStep_ > 0.0) || maxSubsteps_ < 1 || !(maxFrame_ >= 0.0))
    throw std::invalid_argument("PhysicsOptions: fixedStep must be > 0, maxSubsteps >= 1 "
                                "and maxFrame >= 0");
  if (backend_) joints_ = std::make_unique<JointDriver>(*backend_);
}

PhysicsSystem::~PhysicsSystem() = default;

void PhysicsSystem::attach(X3DNode *node, X3DExecutionContext &ctx) {
  if (!backend_) return;
  if (!writeListener_) {
    writeListener_ = true;
    ctx.addFieldWriteListener(ctx.guardCallback(*this, [this](const FieldAddress &a) {
      onBodyWrite(a);
    }));
    // §37.2.2.1 and §37.4.10: the step uses the values routes delivered
    // during this timestamp, so it runs once the cascade settles; its
    // write-back then drains in the same timestamp.
    ctx.addPostCascadeHook(ctx.guardCallback(*this, [this](X3DExecutionContext &c) {
      step(c.now(), c);
      c.process();
    }), X3DExecutionContext::PostCascadePhase::Physics);
  }
  if (auto *sensor = dynamic_cast<xn::CollisionSensor *>(node)) {
    reporter_.addSensor(sensor);
    return;
  }
  auto *collection = dynamic_cast<xn::RigidBodyCollection *>(node);
  if (!collection) return;
  // §37.4.11: enabled says whether this collection runs for each frame, so a
  // disabled one stays a member and starts once it is enabled.
  members_.insert(collection);
  if (collection->getEnabled()) enroll(collection, ctx);
}

void PhysicsSystem::detach(X3DNode *node, X3DExecutionContext &) {
  if (auto *sensor = dynamic_cast<xn::CollisionSensor *>(node))
    reporter_.removeSensor(sensor);
  if (auto *collection = dynamic_cast<xn::RigidBodyCollection *>(node)) {
    members_.erase(collection);
    std::erase(enabledWrites_, collection);
  }
  retire(node);
}

// Build `collection`'s world, bodies and joints in the engine.
void PhysicsSystem::enroll(xn::RigidBodyCollection *collection, X3DExecutionContext &ctx) {
  WorldHandle world = backend_->createWorld(collection->getGravity());
  if (world == kInvalidWorldHandle) return;
  worlds_[collection] = world;
  CollectionState &state = collections_[collection];
  state.world = world;
  // §37.4.6: collidables of a CollisionSpace with useGeometry FALSE collide
  // by their bounds; a disabled CollisionSpace or collider takes its
  // collidables out of collision detection (§37.3.2, §37.4.4).
  const ColliderFilter filter = colliderFilter(*collection, &state.spaces);
  // §37.4.11: Contacts sent to set_contacts act on the next step.
  collection->setOnSet_contactsHandler(
      ctx.guardCallback(*this, [this, collection](const MFNode &contacts) {
        if (auto it = collections_.find(collection); it != collections_.end())
          it->second.contacts = contacts;
      }));

  // RigidBody* -> BodyHandle, for resolving joints' body1/body2 below. Scoped
  // to this collection (each world owns its own bodies + joints).
  std::unordered_map<const xn::RigidBody *, BodyHandle> handleFor;

  for (const auto &bodyNode : collection->getBodies()) {
    auto *body = dynamic_cast<xn::RigidBody *>(bodyNode.get());
    if (!body) continue;

    std::vector<PlacedCollidable> placed = placedCollidables(*body, {});
    BodyShape bodyShape;
    if (!shapeOf(*body, ctx, filter, placed, bodyShape)) {
      // Every enabled collidable has geometry with no surface (lines,
      // points, empty) or past the triangle budget.
      ++droppedBodies_;
      std::cerr << "[PhysicsSystem] RigidBody collidables have no surface to "
                   "collide with; excluding body from simulation "
                   "(droppedBodyCount="
                << droppedBodies_ << ")\n";
      continue;
    }
    skippedParts_ += bodyShape.skippedParts;

    BodyHandle handle = backend_->addBody(
        world, bodyShape.shape, massOf(*body), body->getFixed(), body->getPosition(),
        body->getOrientation(), body->getLinearVelocity(),
        body->getAngularVelocity());
    if (handle == kInvalidBodyHandle) {
      // The engine refused it (its world is full).
      ++droppedBodies_;
      std::cerr << "[PhysicsSystem] the physics engine did not accept a RigidBody "
                   "(world capacity reached?); excluding body from simulation "
                   "(droppedBodyCount="
                << droppedBodies_ << ")\n";
      continue;
    }
    // §37 useGlobalGravity: FALSE -> the body ignores the collection's gravity.
    backend_->setGravityFactor(world, handle,
                               body->getUseGlobalGravity() ? 1.0f : 0.0f);
    // §37: a RigidBody with enabled=FALSE "is not part of the calculations".
    // It stays in the world, out of the simulation, until it is enabled, and
    // before the joints are built so that a joint on it holds nothing.
    if (!body->getEnabled()) backend_->setBodyEnabled(world, handle, false);
    Mapped mapped{body, world, handle, body->getPosition(), body->getOrientation(),
                  body->getLinearVelocity(), body->getAngularVelocity(), std::move(placed),
                  body->getFixed(), std::nullopt, false};
    mapped.collection = collection;
    mapped.config = configOf(*body);
    bodies_.push_back(std::move(mapped));
    firstBodyIndex_.try_emplace(body, bodies_.size() - 1);
    handleFor.emplace(body, handle);
    // Record the resolution so drained contacts (world,handle) map back to the
    // scene nodes, with a stable ordinal for deterministic contact ordering.
    bodyRef_[{world, handle}] =
        BodyRef{bodyNode, std::move(bodyShape.partNodes), nextOrdinal_++};
  }

  // Joints require every body in the collection to exist.
  joints_->attach(*collection, world, handleFor);

  state.gravity = collection->getGravity();
  syncCollectionSettings();
  syncContactSoftness();
}

// Take `node` out of the engine: a collection's world, or one body.
void PhysicsSystem::retire(X3DNode *node) {
  if (auto *collection = dynamic_cast<xn::RigidBodyCollection *>(node);
      collection && collections_.erase(collection))
    collection->setOnSet_contactsHandler({});
  WorldHandle world = kInvalidWorldHandle;
  if (auto it = worlds_.find(node); it != worlds_.end()) {
    world = it->second;
    worlds_.erase(it);
    if (joints_) joints_->detachWorld(world);
    if (backend_) backend_->destroyWorld(world);
  }
  if (world == kInvalidWorldHandle && !firstBodyIndex_.contains(node)) return;
  const auto removed = std::erase_if(bodies_, [&](const Mapped &m) {
    if (world != kInvalidWorldHandle && m.world == world) return true;
    if (m.body != node) return false;
    // The collection stays: take the body out of the engine too, so it no
    // longer moves or collides (§37: only bodies in the scene are simulated).
    if (backend_) backend_->removeBody(m.world, m.handle);
    return true;
  });
  if (removed != 0) {
    firstBodyIndex_.clear();
    for (std::size_t i = 0; i < bodies_.size(); ++i)
      firstBodyIndex_.try_emplace(bodies_[i].body, i);
  }
  for (auto it = bodyRef_.begin(); it != bodyRef_.end();) {
    if (it->second.bodyNode.get() == node ||
        (world != kInvalidWorldHandle && it->first.first == world))
      it = bodyRef_.erase(it);
    else ++it;
  }
}

// §37.4.11: start a collection enabled since the last step and stop one
// disabled since, before this frame's step. A restarted collection resumes
// from its bodies' current field values.
void PhysicsSystem::applyEnabledWrites(X3DExecutionContext &ctx) {
  if (enabledWrites_.empty()) return;
  const std::vector<xn::RigidBodyCollection *> writes = std::move(enabledWrites_);
  enabledWrites_.clear();
  for (xn::RigidBodyCollection *collection : writes) {
    if (!members_.contains(collection)) continue;
    const bool running = worlds_.contains(collection);
    if (collection->getEnabled() && !running) enroll(collection, ctx);
    else if (!collection->getEnabled() && running) retire(collection);
  }
}

void PhysicsSystem::step(double now, X3DExecutionContext &ctx) {
  if (!backend_) return;
  applyEnabledWrites(ctx);
  if (bodies_.empty()) {
    // Nothing runs, but the clock keeps going: a collection enabled later
    // starts from that frame, not from the last step before it stopped.
    haveLast_ = true;
    lastNow_ = now;
    accumulator_ = 0.0;
    return;
  }

  // Guard the step to fire once per timestamp: the context re-invokes update()
  // on every cascade do-while pass (§4.4.8.3 step 4); stepping the integrator
  // N times per tick would desynchronize physics from wall-clock and break
  // determinism. Only the first invocation for a given `now` steps + writes.
  if (haveStepped_ && now == steppedAt_) return;

  double dt = 0.0;
  if (haveLast_) dt = now - lastNow_;
  haveLast_ = true;
  lastNow_ = now;
  haveStepped_ = true;
  steppedAt_ = now;
  lastSubsteps_ = 0;
  if (dt <= 0.0) return;  // no time elapsed yet (first frame) -> nothing to do
  // Bound a huge first/paused frame so the accumulator can't explode.
  if (dt > maxFrame_) dt = maxFrame_;

  // Fixed-timestep substepping: integrate the elapsed dt in fixedStep_ chunks
  // (plus the leftover from prior frames). This makes the result independent of
  // the caller's fps and keeps it deterministic — the integrator always sees
  // the same fixed dt regardless of frame cadence. Each distinct world is
  // stepped the same number of substeps.
  accumulator_ += dt;
  // `now` and the previous tick time are each rounded to the clock's
  // precision, so a tick a whole number of steps long can measure a few ulps
  // short of them. A step is due within that rounding: the number of steps a
  // tick takes then does not depend on the clock's origin.
  const double magnitude = std::abs(now);
  const double ulp = std::nextafter(magnitude, std::numeric_limits<double>::infinity()) - magnitude;
  const double due = fixedStep_ - std::min(4.0 * ulp, fixedStep_ * 1e-3);
  int planned = 0;
  for (double left = accumulator_; left >= due && planned < maxSubsteps_; left -= fixedStep_)
    ++planned;
  if (planned > 0) {
    rebuildShapes(ctx);
    syncBodies(ctx);
    syncCollectionSettings();
    syncContactSoftness();
  }
  // A host-moved fixed body reaches its new pose over this tick's steps.
  if (planned > 0)
    for (auto &m : bodies_)
      if (m.target && m.config.enabled) {
        backend_->setKinematicTarget(m.world, m.handle, m.target->first, m.target->second,
                                     planned * fixedStep_);
        m.target.reset();
        m.kinematicMoving = true;
      }
  int substeps = 0;
  while (accumulator_ >= due && substeps < maxSubsteps_) {
    // §37: forces/torques are applied every frame (continuously, until the
    // author resets them). Re-apply before each substep — engines clear
    // accumulated forces after each integration.
    if (substeps == 0) joints_->syncParameters();
    joints_->applyForces();
    for (const auto &m : bodies_) applyBodyForces(m);
    joints_->clearPushes();
    WorldHandle lastWorld = kInvalidWorldHandle;
    for (const auto &m : bodies_) {
      if (m.world != lastWorld) {
        applyContacts(*m.collection, planned, substeps == 0);
        backend_->step(m.world, fixedStep_);
        lastWorld = m.world;
      }
    }
    accumulator_ -= fixedStep_;
    ++substeps;
  }
  // Steps past maxSubsteps are dropped, not queued for the next tick.
  if (substeps == maxSubsteps_ && accumulator_ >= due)
    accumulator_ = std::fmod(accumulator_, fixedStep_);
  lastSubsteps_ = substeps;
  if (substeps == 0) return;  // not enough time accumulated to take a step yet
  // §37.4.11: a set_contacts set holds for one frame.
  lastAppliedContacts_ = appliedThisTick_;
  appliedThisTick_ = 0;
  for (auto &[collection, state] : collections_) state.contacts.clear();

  // Write back each body's integrated pose and changed velocities: they
  // write the RigidBody's own fields and fan out along the author ROUTEs to
  // the Transforms. An author write already reached the backend through
  // onBodyWrite, so the integrated pose starts from it.
  for (auto &m : bodies_) {
    if (!m.config.enabled) continue; // out of the calculations: nothing to report
    SFVec3f pos{0, 0, 0}, lin{0, 0, 0}, ang{0, 0, 0};
    SFRotation ori{0, 0, 1, 0};
    backend_->getBodyTransform(m.world, m.handle, pos, ori);
    backend_->getBodyVelocity(m.world, m.handle, lin, ang);
    m.pos = pos;
    m.ori = ori;
    ctx.postPhysicalEvent(m.body, "position", std::any(pos));
    ctx.postPhysicalEvent(m.body, "orientation", std::any(ori));
    if (!same(lin, m.lin)) {
      m.lin = lin;
      ctx.postPhysicalEvent(m.body, "linearVelocity", std::any(lin));
    }
    if (!same(ang, m.ang)) {
      m.ang = ang;
      ctx.postPhysicalEvent(m.body, "angularVelocity", std::any(ang));
    }
    autoDisable(m, lin, ang, substeps * fixedStep_);
    // §37.3.1: each collidable sits at its authored offset from the body's
    // centre, so the rendered geometry follows the body.
    const Quat q = quatFromRotation(ori);
    for (const auto &c : m.collidables) {
      const Quat v = quatMul(quatMul(q, Quat{c.translation.x, c.translation.y, c.translation.z, 0}),
                             Quat{-q.x, -q.y, -q.z, q.w});
      const SFVec3f at{pos.x + float(v.x), pos.y + float(v.y), pos.z + float(v.z)};
      const SFRotation turn = rotationFromQuat(quatMul(q, quatFromRotation(c.rotation)));
      if (!same(at, c.node->getTranslation()))
        ctx.postPhysicalEvent(c.node, "translation", std::any(at));
      if (!same(turn, c.node->getRotation()))
        ctx.postPhysicalEvent(c.node, "rotation", std::any(turn));
    }
  }
  // A kinematic body stops at its target until the host moves it again.
  for (auto &m : bodies_)
    if (m.kinematicMoving) {
      backend_->setBodyVelocity(m.world, m.handle, SFVec3f{0, 0, 0}, SFVec3f{0, 0, 0});
      m.kinematicMoving = false;
    }
  // §37 joint outputs (forceOutput) from the integrated poses.
  joints_->postOutputs(ctx);

  // §37 contact reporting: drain each world's contacts, resolve handles to the
  // scene's RigidBody/CollidableShape nodes (with a stable pairKey), and let
  // the reporter emit CollisionSensor.contacts/intersections/isActive. The
  // response solve already happened inside the backend — this is read-only.
  std::vector<ResolvedContact> resolved;
  std::vector<ContactPoint> buf;
  // Precondition: bodies_ is grouped by world — attach() pushes all of a
  // collection's bodies contiguously and each collection gets its own world
  // (createWorld per RigidBodyCollection), so a simple lastDrained sentinel
  // drains each distinct world exactly once.
  WorldHandle lastDrained = kInvalidWorldHandle;
  for (const auto &m : bodies_) {
    if (m.world == lastDrained) continue;
    lastDrained = m.world;
    buf.clear();
    backend_->drainContacts(m.world, buf);
    for (const ContactPoint &cp : buf) {
      auto a = bodyRef_.find({m.world, cp.bodyA});
      auto b = bodyRef_.find({m.world, cp.bodyB});
      if (a == bodyRef_.end() || b == bodyRef_.end()) {
        ++unmappedContacts_;  // a collidable not tied to an enrolled body
        continue;
      }
      // body1/geometry1 follow the engine's manifold body-A ordering (not the
      // pairKey ordinal order); pairKey below canonicalizes dedupe/emission
      // order, but which scene body lands in Contact.body1 vs body2 is
      // engine-determined (and reproducible for a fixed deterministic sim).
      ResolvedContact rc;
      rc.body1 = a->second.bodyNode;
      rc.body2 = b->second.bodyNode;
      rc.geometry1 = a->second.part(cp.partA);
      rc.geometry2 = b->second.part(cp.partB);
      rc.position = cp.position;
      rc.normal = cp.normal;
      rc.depth = cp.depth;
      const std::uint32_t oa = a->second.ordinal;
      const std::uint32_t ob = b->second.ordinal;
      rc.pairKey = (std::uint64_t(std::min(oa, ob)) << 32) | std::max(oa, ob);
      const std::uint32_t lowPart = oa <= ob ? cp.partA : cp.partB;
      const std::uint32_t highPart = oa <= ob ? cp.partB : cp.partA;
      rc.partKey = (std::uint64_t(highPart) << 32) | lowPart;
      resolved.push_back(std::move(rc));
    }
  }
  reporter_.report(resolved, ctx);
}

std::size_t PhysicsSystem::bodyCount() const {
  return static_cast<std::size_t>(std::count_if(
      bodies_.begin(), bodies_.end(), [](const Mapped &m) { return m.config.enabled; }));
}

std::size_t PhysicsSystem::jointCount() const { return joints_ ? joints_->jointCount() : 0; }

std::optional<BodyState> PhysicsSystem::bodyState(const xn::RigidBody &body) const {
  if (!backend_) return std::nullopt;
  for (const Mapped &m : bodies_) {
    if (m.body != &body) continue;
    if (!m.config.enabled) return std::nullopt;
    BodyState state;
    backend_->getBodyTransform(m.world, m.handle, state.position, state.orientation);
    backend_->getBodyVelocity(m.world, m.handle, state.linearVelocity, state.angularVelocity);
    state.awake = backend_->isBodyActive(m.world, m.handle);
    return state;
  }
  return std::nullopt;
}

double PhysicsSystem::fixedStep() const { return fixedStep_; }

int PhysicsSystem::maxSubsteps() const { return maxSubsteps_; }

double PhysicsSystem::maxFrame() const { return maxFrame_; }

int PhysicsSystem::lastSubstepCount() const { return lastSubsteps_; }

std::size_t PhysicsSystem::droppedBodyCount() const { return droppedBodies_; }

std::size_t PhysicsSystem::skippedCollidableCount() const { return skippedParts_; }

std::size_t PhysicsSystem::unmappedContactCount() const { return unmappedContacts_; }

std::size_t PhysicsSystem::lastAppliedContactCount() const { return lastAppliedContacts_; }

std::size_t PhysicsSystem::ignoredContactCount() const { return ignoredContacts_; }

// §37.4.4, §37.4.11: the engine's contacts are softened by the collider's
// softnessConstantForceMix / softnessErrorCorrection when its
// appliedParameters selects CONSTANT_FORCE / ERROR_REDUCTION, and by the
// collection's constantForceMix / errorCorrection otherwise; the
// collection's maxCorrectionSpeed caps the correction. Sent when they
// change, so run-time writes take effect on the next step.
void PhysicsSystem::syncContactSoftness() {
  for (auto &[collection, state] : collections_) {
    float cfm = collection->getConstantForceMix();
    float erp = collection->getErrorCorrection();
    if (auto *cc =
            dynamic_cast<const xn::CollisionCollection *>(collection->getCollider().get())) {
      const auto ap = cc->getAppliedParameters();
      auto selected = [&](AppliedParametersChoices c) {
        return std::find(ap.begin(), ap.end(), c) != ap.end();
      };
      if (selected(AppliedParametersChoices::CONSTANT_FORCE))
        cfm = cc->getSoftnessConstantForceMix();
      if (selected(AppliedParametersChoices::ERROR_REDUCTION))
        erp = cc->getSoftnessErrorCorrection();
    }
    const ContactSoftness softness{cfm, erp, collection->getMaxCorrectionSpeed()};
    if (state.contactSoftness && *state.contactSoftness == softness) continue;
    state.contactSoftness = softness;
    backend_->setContactSoftness(state.world, softness);
  }
}

// §37.4.11: gravity, the solver fields and the collider's contact response
// are sent when they change, so run-time writes take effect on the next
// step. Each solver field is sent only when it differs from its §37
// default, so at the defaults the backend keeps its own settings.
void PhysicsSystem::syncCollectionSettings() {
  for (auto &[collection, state] : collections_) {
    if (!same(collection->getGravity(), state.gravity)) {
      state.gravity = collection->getGravity();
      backend_->setGravity(state.world, state.gravity);
    }
    // appliedParameters selects which response params the solver applies:
    // FRICTION_COEFFICIENT-2 gates frictionCoefficients, BOUNCE gates bounce
    // (default ["BOUNCE"]). A selected param overrides the engine default
    // even when its value is 0 (an explicit author choice); an unselected
    // param stays -1 (engine default left untouched). Scalar friction uses
    // .x; anisotropic .y is unsupported.
    float friction = -1.0f, restitution = -1.0f;
    if (auto *cc =
            dynamic_cast<xn::CollisionCollection *>(collection->getCollider().get())) {
      const auto ap = cc->getAppliedParameters();
      auto selected = [&](AppliedParametersChoices c) {
        return std::find(ap.begin(), ap.end(), c) != ap.end();
      };
      if (selected(AppliedParametersChoices::FRICTION_COEFFICIENT_2))
        friction = cc->getFrictionCoefficients().x;
      if (selected(AppliedParametersChoices::BOUNCE)) restitution = cc->getBounce();
    }
    if (state.response != std::pair{friction, restitution}) {
      state.response = std::pair{friction, restitution};
      backend_->setContactResponse(state.world, friction, restitution);
    }
    // constantForceMix reaches the joints through their ConstraintDesc and
    // the contacts through syncContactSoftness.
    SolverSettings solver;
    if (collection->getIterations() != xn::RigidBodyCollection::getDefaultIterations())
      solver.velocityIterations = collection->getIterations();
    if (collection->getErrorCorrection() !=
        xn::RigidBodyCollection::getDefaultErrorCorrection())
      solver.errorCorrection = collection->getErrorCorrection();
    if (collection->getContactSurfaceThickness() !=
        xn::RigidBodyCollection::getDefaultContactSurfaceThickness())
      solver.contactSurfaceThickness = collection->getContactSurfaceThickness();
    if (collection->getMaxCorrectionSpeed() !=
        xn::RigidBodyCollection::getDefaultMaxCorrectionSpeed())
      solver.maxCorrectionSpeed = collection->getMaxCorrectionSpeed();
    solver.preferAccuracy = collection->getPreferAccuracy();
    if (state.solver != solver) {
      state.solver = solver;
      backend_->setSolverSettings(state.world, solver);
    }
  }
}

// §37.4.10: a change to a body's enabled, fixed, mass, inertia,
// centerOfMass, massDensityModel, geometry or useGlobalGravity takes effect
// from the next step. A body enabled again, or made free, starts from its
// position, orientation and velocity fields.
void PhysicsSystem::syncBodies(X3DExecutionContext &ctx) {
  for (Mapped &m : bodies_) {
    BodyConfig now = configOf(*m.body);
    if (now == m.config) continue;
    const BodyConfig was = std::exchange(m.config, std::move(now));
    const BodyConfig &is = m.config;
    if (is.useGlobalGravity != was.useGlobalGravity)
      backend_->setGravityFactor(m.world, m.handle, is.useGlobalGravity ? 1.0f : 0.0f);
    bool fromFields = false;
    if (is.fixed != was.fixed || is.mass != was.mass || !(is.inertia == was.inertia) ||
        !same(is.centerOfMass, was.centerOfMass) ||
        is.massDensityModel != was.massDensityModel || is.geometry != was.geometry) {
      std::vector<PlacedCollidable> placed = placedCollidables(*m.body, m.collidables);
      BodyShape shape;
      if (shapeOf(*m.body, ctx, colliderFilter(*m.collection), placed, shape) &&
          backend_->rebuildBody(m.world, m.handle, shape.shape, massOf(*m.body), is.fixed)) {
        fromFields = m.fixed && !is.fixed;
        m.fixed = is.fixed;
        m.collidables = std::move(placed);
        if (auto ref = bodyRef_.find({m.world, m.handle}); ref != bodyRef_.end())
          ref->second.partNodes = std::move(shape.partNodes);
        m.target.reset();
        m.kinematicMoving = false;
      }
    }
    if (is.enabled != was.enabled) {
      backend_->setBodyEnabled(m.world, m.handle, is.enabled);
      fromFields = is.enabled;
      m.target.reset();
      m.kinematicMoving = false;
    }
    m.asleep = false;
    m.still = 0.0;
    if (fromFields && is.enabled) {
      m.pos = m.body->getPosition();
      m.ori = m.body->getOrientation();
      m.lin = m.body->getLinearVelocity();
      m.ang = m.body->getAngularVelocity();
      backend_->setBodyTransform(m.world, m.handle, m.pos, m.ori);
      backend_->setBodyVelocity(m.world, m.handle, m.lin, m.ang);
    }
  }
}

PhysicsSystem::BodyConfig PhysicsSystem::configOf(const xn::RigidBody &b) {
  BodyConfig c;
  c.enabled = b.getEnabled();
  c.fixed = b.getFixed();
  c.useGlobalGravity = b.getUseGlobalGravity();
  c.mass = b.getMass();
  c.inertia = b.getInertia();
  c.centerOfMass = b.getCenterOfMass();
  c.massDensityModel = b.getMassDensityModel().get();
  for (const auto &g : b.getGeometry()) c.geometry.push_back(g.get());
  return c;
}

// §37.4.10: the mass properties a body's fields give it. Without an
// authored inertia, a massDensityModel primitive spreads the mass through
// that solid; otherwise the engine derives the inertia from the shape.
MassProperties PhysicsSystem::massOf(const xn::RigidBody &body) {
  MassProperties mp;
  mp.mass = body.getMass();
  const SFMatrix3f inertia = body.getInertia();
  if (!isIdentity3x3(inertia)) {
    mp.overrideInertia = true;
    mp.inertia = inertia;
  } else if (massDensityInertia(body, mp.mass, mp.inertia)) {
    mp.overrideInertia = true;
  }
  mp.centerOfMass = body.getCenterOfMass();
  return mp;
}

// The shape `body` collides and weighs with: its enabled collidables, each
// at its authored offset. §37.4.10: geometry only says how the body
// collides, so without an enabled collidable it still moves under the
// collection's forces, weighing as its massDensityModel primitive or a unit
// sphere and colliding with nothing. False when every enabled collidable
// has no surface.
bool PhysicsSystem::shapeOf(const xn::RigidBody &body, X3DExecutionContext &ctx,
                            const ColliderFilter &filter, const std::vector<PlacedCollidable> &placed,
                            BodyShape &out) {
  extract::MeshBuildOptions meshOptions;
  meshOptions.nurbsWeightMode = ctx.nurbsWeightMode();
  if (buildBodyShape(body, ctx.geoProjection(), meshOptions, out, &filter, &placed))
    return true;
  if (out.enabledCollidables > 0) return false;
  out.shape = massShape(body);
  out.shape.collides = false;
  return true;
}

// The body's top-level collidables at their authored offsets: one in
// `known` keeps the offset recorded there; a new one takes its own
// translation and rotation now.
std::vector<PlacedCollidable> PhysicsSystem::placedCollidables(
    const xn::RigidBody &body, const std::vector<PlacedCollidable> &known) {
  std::vector<PlacedCollidable> out;
  for (const auto &g : body.getGeometry()) {
    auto *c = dynamic_cast<xn::X3DNBodyCollidableNode *>(g.get());
    if (c == nullptr) continue;
    auto it = std::find_if(known.begin(), known.end(),
                           [&](const PlacedCollidable &p) { return p.node == c; });
    out.push_back(it != known.end() ? *it
                                    : PlacedCollidable{c, c->getTranslation(), c->getRotation()});
  }
  return out;
}

bool PhysicsSystem::same(const SFVec3f &a, const SFVec3f &b) {
  return a.x == b.x && a.y == b.y && a.z == b.z;
}

// §37.4.11: resolve the collection's pending Contacts to its bodies and
// apply them as impulses before this step. A body outside the collection
// (or none) is the immovable world.
void PhysicsSystem::applyContacts(const xn::RigidBodyCollection &collection, int planned, bool first) {
  auto it = collections_.find(&collection);
  if (it == collections_.end() || it->second.contacts.empty()) return;
  const CollectionState &state = it->second;
  auto handleOf = [&](const SFNode &node) {
    for (const Mapped &m : bodies_)
      if (m.world == state.world && m.config.enabled &&
          static_cast<const X3DNode *>(m.body) == node.get())
        return m.handle;
    return kInvalidBodyHandle;
  };
  std::vector<ContactConstraint> constraints;
  for (const SFNode &n : state.contacts) {
    auto *contact = dynamic_cast<const xn::Contact *>(n.get());
    if (contact == nullptr) continue;
    ContactConstraint c = contactConstraint(*contact, collection);
    c.body1 = handleOf(contact->getBody1());
    c.body2 = handleOf(contact->getBody2());
    constraints.push_back(c);
  }
  ContactSolveSettings settings;
  settings.iterations = collection.getIterations();
  settings.stepTime = fixedStep_;
  settings.frameTime = std::max(1, planned) * fixedStep_;
  settings.maxCorrectionSpeed = collection.getMaxCorrectionSpeed();
  const std::size_t applied = solveContacts(*backend_, state.world, constraints, settings);
  if (!first) return; // the set is counted once per tick
  appliedThisTick_ += applied;
  ignoredContacts_ += state.contacts.size() - applied;
}

// §37.3.1, §37.3.2, §37.4.4, §37.4.6: a change to a collidable's or
// CollisionSpace's enabled, the collider's enabled or a useGeometry
// rebuilds the shapes of the collection's bodies, keeping their mass and
// pose. A body left with no enabled collidable moves but collides with
// nothing.
void PhysicsSystem::rebuildShapes(X3DExecutionContext &ctx) {
  for (auto &[collection, state] : collections_) {
    if (!state.shapesDirty) continue;
    state.shapesDirty = false;
    state.spaces.clear();
    const ColliderFilter filter = colliderFilter(*collection, &state.spaces);
    for (const Mapped &m : bodies_) {
      if (m.collection != collection) continue;
      BodyShape shape;
      if (!shapeOf(*m.body, ctx, filter, m.collidables, shape))
        continue; // no surface: keep the old shape
      if (!backend_->setBodyShape(m.world, m.handle, shape.shape)) continue;
      if (auto ref = bodyRef_.find({m.world, m.handle}); ref != bodyRef_.end())
        ref->second.partNodes = std::move(shape.partNodes);
    }
  }
}

bool PhysicsSystem::same(const SFRotation &a, const SFRotation &b) {
  return a.x == b.x && a.y == b.y && a.z == b.z && a.angle == b.angle;
}

// §37.4.10: "Setting new values will cause the objects to be moved to the new
// location and orientation for the start of the next evaluation cycle", and
// a new velocity "will reset the body's velocity for the next presentation
// frame". A write equal to the last reported value is the body's own report.
void PhysicsSystem::onBodyWrite(const FieldAddress &a) {
  std::string field = a.field;
  if (field.rfind("set_", 0) == 0) field = field.substr(4);
  if (field == "enabled") {
    if (auto *collection = dynamic_cast<xn::RigidBodyCollection *>(a.node)) {
      if (members_.contains(collection) &&
          std::find(enabledWrites_.begin(), enabledWrites_.end(), collection) ==
              enabledWrites_.end())
        enabledWrites_.push_back(collection);
      return;
    }
    if (dynamic_cast<const xn::X3DNBodyCollidableNode *>(a.node)) {
      for (auto &[collection, state] : collections_) state.shapesDirty = true;
      return;
    }
    for (auto &[collection, state] : collections_)
      if (collection->getCollider().get() == a.node ||
          std::find(state.spaces.begin(), state.spaces.end(), a.node) != state.spaces.end())
        state.shapesDirty = true;
    return;
  }
  if (field == "useGeometry") {
    for (auto &[collection, state] : collections_)
      if (std::find(state.spaces.begin(), state.spaces.end(), a.node) != state.spaces.end())
        state.shapesDirty = true;
    return;
  }
  const bool pose = field == "position" || field == "orientation";
  const bool velocity = field == "linearVelocity" || field == "angularVelocity";
  if (!pose && !velocity) return;
  // Only the written field is compared: the step posts position before
  // orientation (and linearVelocity before angularVelocity), so while the
  // first is delivered the other still holds the previous step's value.
  const auto it = firstBodyIndex_.find(a.node);
  if (it == firstBodyIndex_.end()) return;
  Mapped &m = bodies_[it->second];
  bool moved = false;
  if (field == "position" && !same(m.body->getPosition(), m.pos)) {
    m.pos = m.body->getPosition();
    moved = true;
  } else if (field == "orientation" && !same(m.body->getOrientation(), m.ori)) {
    m.ori = m.body->getOrientation();
    moved = true;
  }
  if (moved) {
    // A fixed body moves kinematically, so what it touches responds; a
    // dynamic body is placed there for the next step.
    if (m.fixed) m.target.emplace(m.pos, m.ori);
    else backend_->setBodyTransform(m.world, m.handle, m.pos, m.ori);
  }
  bool pushed = false;
  if (field == "linearVelocity" && !same(m.body->getLinearVelocity(), m.lin)) {
    m.lin = m.body->getLinearVelocity();
    pushed = true;
  } else if (field == "angularVelocity" && !same(m.body->getAngularVelocity(), m.ang)) {
    m.ang = m.body->getAngularVelocity();
    pushed = true;
  }
  // A fixed body does not move (§37.4.10); the step reports it at rest.
  if (pushed && !m.fixed) backend_->setBodyVelocity(m.world, m.handle, m.lin, m.ang);
}

// §37.4.10 autoDisable: a body whose linear and angular speeds stay at or
// below disableLinearSpeed and disableAngularSpeed for disableTime seconds
// is put to sleep until a contact, joint, force or author write wakes it.
// Both the body's and its collection's autoDisable must be TRUE. Each
// threshold is the body's own when non-zero, else the collection's; a zero
// speed means at rest (0.03 m/s or rad/s of solver noise) and a zero time
// 0.5 s, so a body passing through zero speed at the top of a throw keeps
// moving.
void PhysicsSystem::autoDisable(Mapped &m, const SFVec3f &lin, const SFVec3f &ang, double elapsed) {
  if (m.fixed) return;
  if (m.asleep) {
    if (!backend_->isBodyActive(m.world, m.handle)) return;
    m.asleep = false; // woken
    m.still = 0.0;
  }
  const xn::RigidBody &b = *m.body;
  const xn::RigidBodyCollection &c = *m.collection;
  if (!b.getAutoDisable() || !c.getAutoDisable()) {
    m.still = 0.0;
    return;
  }
  auto pick = [](double own, double shared, double rest) {
    return own > 0.0 ? own : shared > 0.0 ? shared : rest;
  };
  constexpr double kRestSpeed = 0.03, kRestTime = 0.5;
  const double linLimit = pick(b.getDisableLinearSpeed(), c.getDisableLinearSpeed(), kRestSpeed);
  const double angLimit = pick(b.getDisableAngularSpeed(), c.getDisableAngularSpeed(), kRestSpeed);
  const double time = pick(b.getDisableTime(), c.getDisableTime(), kRestTime);
  auto length = [](const SFVec3f &v) {
    return std::sqrt(double(v.x) * v.x + double(v.y) * v.y + double(v.z) * v.z);
  };
  if (length(lin) <= linLimit && length(ang) <= angLimit) m.still += elapsed;
  else m.still = 0.0;
  if (m.still >= time) {
    backend_->setBodyActive(m.world, m.handle, false);
    m.asleep = true;
  }
}

/** §37.4.10 forces/torques persist until reset. Reapply them before each substep. */
void PhysicsSystem::applyBodyForces(const Mapped &m) {
  SFVec3f force{0, 0, 0};
  for (const SFVec3f &f : m.body->getForces()) {
    force.x += f.x;
    force.y += f.y;
    force.z += f.z;
  }
  SFVec3f torque{0, 0, 0};
  for (const SFVec3f &t : m.body->getTorques()) {
    torque.x += t.x;
    torque.y += t.y;
    torque.z += t.z;
  }

  // §37 autoDamp: apply a force/torque opposing the previous frame's motion,
  // scaled by linear/angularDampingFactor (the spec's worked example is
  // force = dampingFactor × velocity × -1).
  if (m.body->getAutoDamp()) {
    SFVec3f lin{0, 0, 0}, ang{0, 0, 0};
    backend_->getBodyVelocity(m.world, m.handle, lin, ang);
    const float kl = m.body->getLinearDampingFactor();
    const float ka = m.body->getAngularDampingFactor();
    force.x -= kl * lin.x;
    force.y -= kl * lin.y;
    force.z -= kl * lin.z;
    torque.x -= ka * ang.x;
    torque.y -= ka * ang.y;
    torque.z -= ka * ang.z;
  }
  // SliderJoint.sliderForce and MotorJoint torques on this body.
  SFVec3f jf{0, 0, 0}, jt{0, 0, 0};
  if (joints_->take(m.world, m.handle, jf, jt)) {
    force.x += jf.x;
    force.y += jf.y;
    force.z += jf.z;
    torque.x += jt.x;
    torque.y += jt.y;
    torque.z += jt.z;
  }
  backend_->applyForce(m.world, m.handle, force, torque);
}

/// True iff a 3x3 matrix equals the identity (the §37 inertia default). Exact
/// compare: the codegen default is exactly identity; an author who writes
/// identity has authored the degenerate case we treat as "derive from shape".
bool PhysicsSystem::isIdentity3x3(const SFMatrix3f &m) {
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c)
      if (m.matrix[r][c] != (r == c ? 1.0f : 0.0f)) return false;
  return true;
}

SFNode PhysicsSystem::BodyRef::part(std::uint32_t i) const {
  if (partNodes.empty()) return nullptr;
  return partNodes[std::min<std::size_t>(i, partNodes.size() - 1)];
}

std::shared_ptr<PhysicsSystem> attachPhysics(Scene &scene, X3DExecutionContext &ctx,
                                             PhysicsOptions options) {
  if (!options.backend) return nullptr;
  std::vector<X3DNode *> collections, sensors;
  detail::forEachNode(scene, [&](X3DNode *n) {
    if (dynamic_cast<const xn::RigidBodyCollection *>(n)) collections.push_back(n);
    else if (dynamic_cast<const xn::CollisionSensor *>(n)) sensors.push_back(n);
  });
  if (collections.empty()) return nullptr;
  auto physics = std::make_shared<PhysicsSystem>(std::move(options));
  for (X3DNode *n : sensors) physics->attach(n, ctx);
  for (X3DNode *n : collections) physics->attach(n, ctx);
  ctx.addSystem(physics);
  return physics;
}

} // namespace x3d::runtime
