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
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/X3DNBodyCollidableNode.hpp"
#include "x3d/nodes/X3DNBodyCollisionSpaceNode.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>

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
  if (backend_ && options.reportContacts) tracker_.emplace();
}

PhysicsSystem::~PhysicsSystem() = default;

void PhysicsSystem::attach(X3DNode *node, X3DExecutionContext &ctx) {
  if (!backend_) return;
  auto *sensor = dynamic_cast<xn::CollisionSensor *>(node);
  auto *collection = dynamic_cast<xn::RigidBodyCollection *>(node);
  if (!sensor && !collection) return;
  if (!writeListener_) { // a scene without physics pays for neither callback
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
  if (sensor) {
    reporter_.addSensor(sensor);
    sceneryDirty_ = true;
    return;
  }
  // §37.4.11: enabled says whether this collection runs for each frame, so a
  // disabled one stays a member and starts once it is enabled.
  members_.insert(collection);
  sceneryDirty_ = true;
  if (collection->getEnabled()) enroll(collection, ctx);
}

void PhysicsSystem::detach(X3DNode *node, X3DExecutionContext &) {
  if (auto *sensor = dynamic_cast<xn::CollisionSensor *>(node)) {
    reporter_.removeSensor(sensor);
    sceneryDirty_ = true;
  }
  if (auto *collection = dynamic_cast<xn::RigidBodyCollection *>(node)) {
    members_.erase(collection);
    sceneryDirty_ = true;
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
  sceneryDirty_ = true;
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

  enrollBodies(*collection, state, filter, ctx);

  // Joints require every body in the collection to exist.
  joints_->attach(*collection, world);

  state.gravity = collection->getGravity();
  syncCollectionSettings();
  syncContactSoftness();
}

// Bring the engine's bodies in line with the bodies field: each listed body is
// simulated once, however often it is listed.
void PhysicsSystem::enrollBodies(xn::RigidBodyCollection &collection, CollectionState &state,
                                 const ColliderFilter &filter, X3DExecutionContext &ctx) {
  std::unordered_set<const X3DNode *> held;
  for (const Mapped &m : bodies_)
    if (m.collection == &collection) held.insert(m.body);
  state.listed.clear();
  state.retryDropped = false;
  const auto dropped = std::exchange(state.dropped, {});
  for (const SFNode &node : collection.getBodies()) {
    state.listed.push_back(node.get());
    if (!dynamic_cast<const xn::RigidBody *>(node.get()) || !held.insert(node.get()).second) continue;
    enrollBody(collection, state, node, filter, ctx);
    if (state.dropped.contains(node.get()) && !dropped.contains(node.get()))
      std::cerr << "[PhysicsSystem] excluding a RigidBody from the simulation: its collidables have "
                   "no surface to collide with, or the engine's world is full\n";
  }
}

void PhysicsSystem::enrollBody(xn::RigidBodyCollection &collection, CollectionState &state,
                               const SFNode &bodyNode, const ColliderFilter &filter,
                               X3DExecutionContext &ctx) {
  auto *body = dynamic_cast<xn::RigidBody *>(bodyNode.get());
  const WorldHandle world = state.world;
  Mapped mapped;
  mapped.body = body;
  mapped.world = world;
  mapped.sources = shapeSources(*body);
  sources_.insert(mapped.sources.begin(), mapped.sources.end());
  mapped.collidables = placedCollidables(*body, {});
  BodyShape bodyShape;
  if (!shapeOf(*body, ctx, filter, mapped.collidables, bodyShape)) {
    // Every enabled collidable has geometry with no surface (lines, points,
    // empty) or past the triangle budget.
    state.dropped.insert(body);
    return;
  }
  const BodyHandle handle = backend_->addBody(
      world, bodyShape.shape, massOf(*body), body->getFixed(), body->getPosition(),
      body->getOrientation(), body->getLinearVelocity(), body->getAngularVelocity());
  if (handle == kInvalidBodyHandle) { // the engine's world is full
    state.dropped.insert(body);
    return;
  }
  // §37 useGlobalGravity: FALSE -> the body ignores the collection's gravity.
  backend_->setGravityFactor(world, handle, body->getUseGlobalGravity() ? 1.0f : 0.0f);
  // §37: a RigidBody with enabled=FALSE "is not part of the calculations".
  // It stays in the world, out of the simulation, until it is enabled, and
  // before the joints are built so that a joint on it holds nothing.
  if (!body->getEnabled()) backend_->setBodyEnabled(world, handle, false);
  mapped.handle = handle;
  mapped.pos = body->getPosition();
  mapped.ori = body->getOrientation();
  mapped.lin = body->getLinearVelocity();
  mapped.ang = body->getAngularVelocity();
  mapped.fixed = body->getFixed();
  mapped.collection = &collection;
  mapped.config = configOf(*body);
  mapped.skippedParts = bodyShape.skippedParts;
  // Record the resolution so drained contacts (world,handle) map back to the
  // scene nodes, with a stable ordinal for deterministic contact ordering.
  bodyRefs_[world][handle] = BodyRef{bodyNode, std::move(bodyShape.partNodes), nextOrdinal_++};
  joints_->addBody(world, body, handle);
  // The step takes bodies_ world by world, so a world's bodies stay together.
  const auto last = std::find_if(bodies_.rbegin(), bodies_.rend(),
                                 [&](const Mapped &m) { return m.world == world; });
  if (last == bodies_.rbegin() || last == bodies_.rend()) {
    bodies_.push_back(std::move(mapped));
    firstBodyIndex_.try_emplace(body, bodies_.size() - 1);
  } else {
    bodies_.insert(last.base(), std::move(mapped));
    reindex();
  }
}

// §37.4.11: bodies is an inputOutput field. Before a step, take out the bodies
// it no longer lists and enroll the ones it gained.
void PhysicsSystem::syncMembers(X3DExecutionContext &ctx) {
  for (auto &[collection, state] : collections_) {
    const MFNode &now = collection->getBodies();
    if (!state.retryDropped &&
        std::equal(now.begin(), now.end(), state.listed.begin(), state.listed.end(),
                   [](const SFNode &a, const X3DNode *b) { return a.get() == b; }))
      continue;
    sceneryDirty_ = true;
    std::unordered_set<const X3DNode *> listed;
    for (const SFNode &n : now) listed.insert(n.get());
    std::vector<const xn::RigidBody *> gone;
    for (const Mapped &m : bodies_)
      if (m.collection == collection && !listed.contains(m.body)) gone.push_back(m.body);
    drop(gone, *collection);
    enrollBodies(*collection, state, colliderFilter(*collection, nullptr), ctx);
  }
}

// Take bodies out of one collection's world.
void PhysicsSystem::drop(const std::vector<const xn::RigidBody *> &bodies,
                         const xn::RigidBodyCollection &from) {
  if (bodies.empty()) return;
  std::erase_if(bodies_, [&](const Mapped &m) {
    if (m.collection != &from || std::find(bodies.begin(), bodies.end(), m.body) == bodies.end())
      return false;
    release(m);
    return true;
  });
  reindex();
}

// Take one body out of an engine world that stays, so it no longer moves or
// collides (§37: only the collection's bodies are simulated).
void PhysicsSystem::release(const Mapped &m) {
  park(m.collidables);
  backend_->removeBody(m.world, m.handle);
  joints_->removeBody(m.world, m.body);
  if (auto it = collections_.find(const_cast<xn::RigidBodyCollection *>(m.collection));
      it != collections_.end())
    it->second.wake = true;
  // Last: this may hold the only reference to the node.
  bodyRefs_.at(m.world).erase(m.handle);
}

// Remember the authored offset of each collidable the step has moved.
void PhysicsSystem::park(const std::vector<PlacedCollidable> &collidables) {
  std::erase_if(parked_, [](const auto &entry) { return entry.second.owner.expired(); });
  for (const PlacedCollidable &p : collidables)
    if (p.written)
      parked_.insert_or_assign(p.node.get(), Parked{p.node, p.translation, p.rotation, *p.written});
}

void PhysicsSystem::reindex() {
  firstBodyIndex_.clear();
  sources_.clear();
  for (std::size_t i = 0; i < bodies_.size(); ++i) {
    firstBodyIndex_.try_emplace(bodies_[i].body, i);
    sources_.insert(bodies_[i].sources.begin(), bodies_[i].sources.end());
  }
  for (auto &[collection, state] : collections_)
    if (!state.dropped.empty())
      for (const SFNode &n : collection->getBodies())
        if (auto *body = dynamic_cast<const xn::RigidBody *>(n.get());
            body && state.dropped.contains(body)) {
          const auto sources = shapeSources(*body);
          sources_.insert(sources.begin(), sources.end());
        }
}

// Take `node` out of the engine: a collection's world, or one body.
void PhysicsSystem::retire(X3DNode *node) {
  if (!backend_) return;
  if (auto *collection = dynamic_cast<xn::RigidBodyCollection *>(node)) {
    if (collections_.erase(collection)) collection->setOnSet_contactsHandler({});
    const auto it = worlds_.find(node);
    if (it == worlds_.end()) return;
    const WorldHandle world = it->second;
    worlds_.erase(it);
    joints_->detachWorld(world);
    backend_->destroyWorld(world);
    std::erase_if(bodies_, [&](const Mapped &m) {
      if (m.world == world) park(m.collidables);
      return m.world == world;
    });
    reindex();
    resting_.erase(world);
    bodyRefs_.erase(world);
    return;
  }
  auto *body = dynamic_cast<const xn::RigidBody *>(node);
  if (!body || !firstBodyIndex_.contains(body)) return;
  // The collections stay, so each loses the body and the joints on it.
  if (std::erase_if(bodies_, [&](const Mapped &m) {
        if (m.body != body) return false;
        release(m);
        return true;
      }))
    reindex();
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
  if (bodies_.empty()) syncMembers(ctx);
  if (bodies_.empty()) {
    // Nothing runs, but the clock keeps going: a collection enabled later
    // starts from that frame, not from the last step before it stopped. No
    // body touches another, and Contacts sent now have nothing to act on.
    reporter_.report({}, ctx);
    if (tracker_) tracker_->update({}, ctx);
    for (auto &[collection, state] : collections_) state.contacts.clear();
    haveLast_ = true;
    lastNow_ = now;
    accumulator_ = 0.0;
    return;
  }

  // Guard the step to fire once per timestamp: the context re-invokes update()
  // on every cascade do-while pass (§4.4.8.3 step 4); stepping the integrator
  // N times per tick would desynchronize physics from wall-clock and break
  // determinism. Only the first invocation for a given `now` steps + writes.
  if (haveStepped_ && now == steppedAt_) {
    if (tracker_) tracker_->idle();
    return;
  }

  double dt = 0.0;
  if (haveLast_) dt = now - lastNow_;
  haveLast_ = true;
  lastNow_ = now;
  haveStepped_ = true;
  steppedAt_ = now;
  lastSubsteps_ = 0;
  if (dt <= 0.0) {  // no time elapsed yet (first frame) -> nothing to do
    if (tracker_) tracker_->idle();
    return;
  }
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
    syncMembers(ctx);
    rebuildShapes(ctx);
    syncBodies(ctx);
    syncScenery(ctx);
    syncCollectionSettings();
    syncContactSoftness();
    wakeCollections();
  }
  // A host-moved fixed body or scenery reaches its new pose over this tick's steps.
  if (planned > 0)
    for (auto &m : bodies_)
      if (m.target && m.config.enabled) {
        backend_->setKinematicTarget(m.world, m.handle, m.target->first, m.target->second,
                                     planned * fixedStep_);
        m.target.reset();
        m.kinematicMoving = true;
      }
  if (planned > 0 && !scenerySources_.empty())
    for (auto &[collection, state] : collections_)
      for (Scenery &s : state.scenery)
        if (std::exchange(s.moved, false) && s.handle != kInvalidBodyHandle) {
          auto *c = dynamic_cast<const xn::X3DNBodyCollidableNode *>(s.node.get());
          backend_->setKinematicTarget(state.world, s.handle, c->getTranslation(),
                                       c->getRotation(), planned * fixedStep_);
          s.moving = true;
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
  if (substeps == 0) {  // not enough time accumulated to take a step yet
    if (tracker_) tracker_->idle();
    return;
  }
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
    for (auto &c : m.collidables) {
      const Quat v = quatMul(quatMul(q, Quat{c.translation.x, c.translation.y, c.translation.z, 0}),
                             Quat{-q.x, -q.y, -q.z, q.w});
      const SFVec3f at{pos.x + float(v.x), pos.y + float(v.y), pos.z + float(v.z)};
      const SFRotation turn = rotationFromQuat(quatMul(q, quatFromRotation(c.rotation)));
      if (!same(at, c.node->getTranslation()))
        ctx.postPhysicalEvent(c.node.get(), "translation", std::any(at));
      if (!same(turn, c.node->getRotation()))
        ctx.postPhysicalEvent(c.node.get(), "rotation", std::any(turn));
      c.written.emplace(at, turn);
    }
  }
  // A kinematic body stops at its target until the host moves it again.
  for (auto &m : bodies_)
    if (m.kinematicMoving) {
      backend_->setBodyVelocity(m.world, m.handle, SFVec3f{0, 0, 0}, SFVec3f{0, 0, 0});
      m.kinematicMoving = false;
    }
  if (!scenerySources_.empty())
    for (auto &[collection, state] : collections_)
      for (Scenery &s : state.scenery)
        if (std::exchange(s.moving, false) && s.handle != kInvalidBodyHandle)
          backend_->setBodyVelocity(state.world, s.handle, SFVec3f{0, 0, 0}, SFVec3f{0, 0, 0});
  // §37 joint outputs (forceOutput) from the integrated poses.
  joints_->postOutputs(ctx);

  // §37 contact reporting: drain each world's contacts, resolve handles to the
  // scene's RigidBody/CollidableShape nodes (with a stable pairKey), and let
  // the reporter emit CollisionSensor.contacts/intersections/isActive and the
  // tracker keep them for the host. The
  // response solve already happened inside the backend — this is read-only.
  std::vector<ResolvedContact> resolved;
  std::vector<ContactPoint> buf;
  const bool reportContacts = reporter_.hasSensors() || tracker_;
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
    const auto &refs = bodyRefs_.at(m.world);
    if (reportContacts) {
      // Bodies at rest together still touch, though the engine skips a pair
      // that is not awake.
      std::vector<ContactPoint> &before = resting_[m.world];
      auto still = [&](BodyHandle h) {
        const auto ref = refs.find(h);
        if (ref == refs.end() || backend_->isBodyActive(m.world, h)) return false;
        if (ref->second.bodyNode == nullptr) return true; // Scenery
        auto *body = dynamic_cast<const xn::RigidBody *>(ref->second.bodyNode.get());
        return body && body->getEnabled();
      };
      const auto fresh = static_cast<std::ptrdiff_t>(buf.size());
      for (const ContactPoint &cp : before)
        if (still(cp.bodyA) && still(cp.bodyB) &&
            std::none_of(buf.begin(), buf.begin() + fresh, [&](const ContactPoint &n) {
              return (n.bodyA == cp.bodyA && n.bodyB == cp.bodyB) ||
                     (n.bodyA == cp.bodyB && n.bodyB == cp.bodyA);
            })) {
          buf.push_back(cp);
          buf.back().impulse = buf.back().approachSpeed = 0.0f;
        }
      before = buf;
    } else {
      resting_.erase(m.world);
    }
    for (const ContactPoint &cp : buf) {
      const auto a = refs.find(cp.bodyA);
      const auto b = refs.find(cp.bodyB);
      if (a == refs.end() || b == refs.end()) {
        ++unmappedContacts_;  // a body the collection no longer holds
        continue;
      }
      // Drain and count unmapped contacts even when nothing needs the nodes.
      if (!reportContacts) continue;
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
      rc.impulse = cp.impulse;
      rc.approachSpeed = cp.approachSpeed;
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
  if (tracker_) tracker_->update(resolved, ctx);
}

std::size_t PhysicsSystem::bodyCount() const {
  return static_cast<std::size_t>(std::count_if(
      bodies_.begin(), bodies_.end(), [](const Mapped &m) { return m.config.enabled; }));
}

std::size_t PhysicsSystem::jointCount() const { return joints_ ? joints_->jointCount() : 0; }

std::optional<BodyState> PhysicsSystem::bodyState(const xn::RigidBody &body) const {
  const auto it = firstBodyIndex_.find(&body);
  if (it == firstBodyIndex_.end()) return std::nullopt;
  const Mapped &m = bodies_[it->second];
  if (!m.config.enabled) return std::nullopt;
  BodyState state;
  backend_->getBodyTransform(m.world, m.handle, state.position, state.orientation);
  backend_->getBodyVelocity(m.world, m.handle, state.linearVelocity, state.angularVelocity);
  state.awake = backend_->isBodyActive(m.world, m.handle);
  return state;
}

const std::vector<BodyContact> &PhysicsSystem::contacts() const {
  static const std::vector<BodyContact> none;
  return tracker_ ? tracker_->contacts() : none;
}

bool PhysicsSystem::reportsContacts() const { return tracker_.has_value(); }

double PhysicsSystem::fixedStep() const { return fixedStep_; }

int PhysicsSystem::maxSubsteps() const { return maxSubsteps_; }

double PhysicsSystem::maxFrame() const { return maxFrame_; }

int PhysicsSystem::lastSubstepCount() const { return lastSubsteps_; }

std::size_t PhysicsSystem::droppedBodyCount() const {
  std::size_t count = 0;
  for (const auto &[collection, state] : collections_) count += state.dropped.size();
  return count;
}

std::size_t PhysicsSystem::skippedCollidableCount() const {
  std::size_t count = 0;
  for (const Mapped &m : bodies_) count += m.skippedParts;
  for (const auto &[collection, state] : collections_)
    for (const Scenery &s : state.scenery) count += s.skippedParts;
  return count;
}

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
      state.wake = true;
    }
    // appliedParameters selects which response params the solver applies:
    // FRICTION_COEFFICIENT-2 gates frictionCoefficients, BOUNCE gates bounce
    // (default ["BOUNCE"]). A selected param overrides the engine default
    // even when its value is 0 (an explicit author choice); an unselected
    // param stays -1 (engine default left untouched). SPEED-1 / SPEED-2 and
    // SLIP-1 / SLIP-2 gate the components of surfaceSpeed and slipFactors.
    float friction = -1.0f, restitution = -1.0f, minBounceSpeed = -1.0f;
    ContactSurface surface;
    if (auto *cc =
            dynamic_cast<xn::CollisionCollection *>(collection->getCollider().get())) {
      const auto ap = cc->getAppliedParameters();
      auto selected = [&](AppliedParametersChoices c) {
        return std::find(ap.begin(), ap.end(), c) != ap.end();
      };
      if (selected(AppliedParametersChoices::FRICTION_COEFFICIENT_2)) {
        const SFVec2f mu = cc->getFrictionCoefficients();
        friction = mu.x;
        if (mu.y != mu.x) surface.friction2 = std::max(0.0f, mu.y);
      }
      auto number = [](float v) { return v == v ? v : 0.0f; };
      const SFVec2f speed = cc->getSurfaceSpeed(), slip = cc->getSlipFactors();
      if (selected(AppliedParametersChoices::SPEED_1)) surface.speed.x = number(speed.x);
      if (selected(AppliedParametersChoices::SPEED_2)) surface.speed.y = number(speed.y);
      if (selected(AppliedParametersChoices::SLIP_1)) surface.slip.x = number(slip.x);
      if (selected(AppliedParametersChoices::SLIP_2)) surface.slip.y = number(slip.y);
      if (selected(AppliedParametersChoices::BOUNCE)) restitution = cc->getBounce();
      if (restitution > 0.0f) minBounceSpeed = std::max(0.0f, cc->getMinBounceSpeed());
    }
    if (state.response != std::pair{friction, restitution}) {
      state.response = std::pair{friction, restitution};
      backend_->setContactResponse(state.world, friction, restitution);
    }
    if (state.surface != surface) {
      state.surface = surface;
      backend_->setContactSurface(state.world, surface);
      state.wake = true; // a belt that starts moves what rests on it
    }
    // constantForceMix reaches the joints through their ConstraintDesc and
    // the contacts through syncContactSoftness.
    SolverSettings solver;
    if (collection->getIterations() != xn::RigidBodyCollection::getDefaultIterations())
      solver.velocityIterations = std::clamp(collection->getIterations(), 1, kMaxSolverIterations);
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
    solver.minBounceSpeed = minBounceSpeed;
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
  std::vector<std::pair<const xn::RigidBody *, const xn::RigidBodyCollection *>> surfaceless;
  const auto touched = std::exchange(touched_, {});
  for (Mapped &m : bodies_) {
    BodyConfig now = configOf(*m.body);
    const bool reshaped = !touched.empty() &&
        (touched.contains(m.body) ||
         std::any_of(m.sources.begin(), m.sources.end(),
                     [&](const X3DNode *n) { return touched.contains(n); }));
    if (!reshaped && now == m.config) continue;
    if (now.geometry != m.config.geometry) sceneryDirty_ = true;
    collections_.find(const_cast<xn::RigidBodyCollection *>(m.collection))->second.wake = true;
    const BodyConfig was = std::exchange(m.config, std::move(now));
    const BodyConfig &is = m.config;
    if (is.useGlobalGravity != was.useGlobalGravity)
      backend_->setGravityFactor(m.world, m.handle, is.useGlobalGravity ? 1.0f : 0.0f);
    bool fromFields = false;
    if (is.fixed != was.fixed || is.mass != was.mass || !(is.inertia == was.inertia) ||
        !same(is.centerOfMass, was.centerOfMass) ||
        is.massDensityModel != was.massDensityModel || is.geometry != was.geometry || reshaped) {
      m.sources = shapeSources(*m.body);
      sources_.insert(m.sources.begin(), m.sources.end());
      std::vector<PlacedCollidable> placed = placedCollidables(*m.body, m.collidables);
      BodyShape shape;
      if (!shapeOf(*m.body, ctx, colliderFilter(*m.collection), placed, shape)) {
        // As when a collection is built: a body without a surface is left out.
        surfaceless.emplace_back(m.body, m.collection);
        continue;
      }
      if (backend_->rebuildBody(m.world, m.handle, shape.shape, massOf(*m.body), is.fixed)) {
        std::erase_if(m.collidables, [&](const PlacedCollidable &old) {
          return std::any_of(placed.begin(), placed.end(),
                             [&](const PlacedCollidable &p) { return p.node == old.node; });
        });
        park(m.collidables);
        m.skippedParts = shape.skippedParts;
        fromFields = m.fixed && !is.fixed;
        m.fixed = is.fixed;
        m.collidables = std::move(placed);
        bodyRefs_.at(m.world).at(m.handle).partNodes = std::move(shape.partNodes);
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
  for (const auto &[body, collection] : surfaceless) {
    drop({body}, *collection);
    collections_.find(const_cast<xn::RigidBodyCollection *>(collection))->second.dropped.insert(body);
  }
}

// §37.4.4, §37.4.5: a collidable that the collider, or a CollisionSensor beside
// the collection's bodies, lists and no RigidBody holds is an immovable obstacle
// to those bodies.
void PhysicsSystem::syncScenery(X3DExecutionContext &ctx) {
  if (!std::exchange(sceneryDirty_, false)) return;
  std::unordered_set<const X3DNode *> held;
  for (const xn::RigidBodyCollection *c : members_)
    for (const SFNode &n : c->getBodies())
      if (auto *body = dynamic_cast<const xn::RigidBody *>(n.get()))
        addWithNested(body->getGeometry(), held);
  scenerySources_.clear();
  for (auto &[collection, state] : collections_) {
    std::unordered_set<const X3DNode *> own;
    for (const SFNode &n : collection->getBodies())
      if (auto *body = dynamic_cast<const xn::RigidBody *>(n.get()))
        addWithNested(body->getGeometry(), own);
    std::vector<Scenery> before = std::exchange(state.scenery, {});
    std::unordered_map<const X3DNode *, std::size_t> known;
    for (std::size_t i = 0; i < before.size(); ++i) known.emplace(before[i].node.get(), i);
    std::unordered_set<const X3DNode *> placed;
    auto list = [&, &state = state](const xn::CollisionCollection *cc, bool sensor) {
      if (cc == nullptr) return;
      const std::vector<SFNode> collidables = listedCollidables(*cc);
      auto among = [](const SFNode &n, const std::unordered_set<const X3DNode *> &set) {
        std::unordered_set<const X3DNode *> all;
        addWithNested({n}, all);
        return std::any_of(all.begin(), all.end(),
                           [&](const X3DNode *c) { return set.contains(c); });
      };
      if (sensor && std::none_of(collidables.begin(), collidables.end(),
                                 [&](const SFNode &n) { return among(n, own); }))
        return;
      const ColliderFilter filter = colliderFilter(cc);
      for (const SFNode &n : collidables) {
        if (among(n, held) || !placed.insert(n.get()).second) continue;
        Scenery s;
        if (const auto was = known.find(n.get()); was != known.end())
          s = std::exchange(before[was->second], {});
        s.node = n;
        if (s.reshape) placeScenery(state, s, filter, ctx);
        scenerySources_.insert(s.sources.begin(), s.sources.end());
        state.scenery.push_back(std::move(s));
      }
    };
    list(dynamic_cast<const xn::CollisionCollection *>(collection->getCollider().get()), false);
    for (const xn::CollisionSensor *sensor : reporter_.sensors())
      if (sensor->getEnabled())
        list(dynamic_cast<const xn::CollisionCollection *>(sensor->getCollider().get()), true);
    for (const Scenery &gone : before) removeScenery(state, gone);
  }
}

// Build, rebuild or take away the engine's body for one piece of scenery.
void PhysicsSystem::placeScenery(CollectionState &state, Scenery &s, const ColliderFilter &filter,
                                 X3DExecutionContext &ctx) {
  auto c = std::dynamic_pointer_cast<xn::X3DNBodyCollidableNode>(s.node);
  s.reshape = false;
  s.sources = shapeSources(MFNode{s.node});
  extract::MeshBuildOptions options;
  options.nurbsWeightMode = ctx.nurbsWeightMode();
  // The engine's body carries the collidable's own placement.
  const std::vector<PlacedCollidable> atOrigin{{c, {0, 0, 0}, {0, 0, 1, 0}, std::nullopt}};
  BodyShape shape;
  const bool built =
      buildBodyShape(MFNode{s.node}, ctx.geoProjection(), options, shape, &filter, &atOrigin);
  s.skippedParts = shape.skippedParts;
  if (!built) {
    removeScenery(state, s);
    s.handle = kInvalidBodyHandle;
    return;
  }
  state.wake = true;
  if (s.handle == kInvalidBodyHandle) {
    s.handle = backend_->addBody(state.world, shape.shape, MassProperties{}, true,
                                 c->getTranslation(), c->getRotation(), {0, 0, 0}, {0, 0, 0});
    if (s.handle == kInvalidBodyHandle) { // the engine's world is full
      s.skippedParts += shape.partNodes.size();
      return;
    }
    bodyRefs_[state.world][s.handle] =
        BodyRef{nullptr, std::move(shape.partNodes), nextOrdinal_++};
    s.moved = false;
  } else if (backend_->rebuildBody(state.world, s.handle, shape.shape, MassProperties{}, true)) {
    bodyRefs_.at(state.world).at(s.handle).partNodes = std::move(shape.partNodes);
  }
}

void PhysicsSystem::removeScenery(CollectionState &state, const Scenery &s) {
  if (s.handle == kInvalidBodyHandle) return;
  backend_->removeBody(state.world, s.handle);
  bodyRefs_.at(state.world).erase(s.handle);
  state.wake = true;
}

// Note a write that changes which collidables are scenery, their shape or
// their place.
void PhysicsSystem::noteSceneryWrite(const X3DNode *node, std::string_view field) {
  const bool lists = field == "collidables" || field == "enabled" || field == "useGeometry" ||
                     field == "collidable";
  if (lists && (dynamic_cast<const xn::X3DNBodyCollidableNode *>(node) ||
                dynamic_cast<const xn::X3DNBodyCollisionSpaceNode *>(node) ||
                dynamic_cast<const xn::CollisionCollection *>(node) ||
                dynamic_cast<const xn::CollisionSensor *>(node))) {
    sceneryDirty_ = true;
    for (auto &[collection, state] : collections_)
      for (Scenery &s : state.scenery) s.reshape = true;
    return;
  }
  if (field == "collider" || field == "bodies") {
    sceneryDirty_ = true;
    // The collider also says how its collidables collide.
    for (auto &[collection, state] : collections_)
      for (Scenery &s : state.scenery) s.reshape = true;
    return;
  }
  if (!scenerySources_.contains(node)) return;
  const bool collidable = dynamic_cast<const xn::X3DNBodyCollidableNode *>(node) != nullptr;
  if (collidable && field != "translation" && field != "rotation" && field != "shape") return;
  if (dynamic_cast<const xn::Shape *>(node) && field != "geometry") return;
  for (auto &[collection, state] : collections_)
    for (Scenery &s : state.scenery) {
      if (s.node.get() == node && field != "shape") {
        s.moved = true;
      } else if (std::find(s.sources.begin(), s.sources.end(), node) != s.sources.end()) {
        s.reshape = true;
        sceneryDirty_ = true;
      }
    }
}

// A sleeping body is held up by what it touched when it fell asleep. When a
// body, shape, joint or gravity of its collection changes, it wakes and settles again.
void PhysicsSystem::wakeCollections() {
  for (auto &[collection, state] : collections_) {
    if (!std::exchange(state.wake, false)) continue;
    for (Mapped &m : bodies_) {
      if (m.collection != collection) continue;
      if (m.asleep) backend_->setBodyActive(m.world, m.handle, true);
      m.asleep = false;
      m.still = 0.0;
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
// `known` keeps the offset recorded there. Another takes its own translation
// and rotation now, unless they are still the world placement a step wrote
// before its body last left the engine.
std::vector<PlacedCollidable> PhysicsSystem::placedCollidables(
    const xn::RigidBody &body, const std::vector<PlacedCollidable> &known) const {
  std::vector<PlacedCollidable> out;
  for (const auto &g : body.getGeometry()) {
    auto c = std::dynamic_pointer_cast<xn::X3DNBodyCollidableNode>(g);
    if (c == nullptr) continue;
    auto it = std::find_if(known.begin(), known.end(),
                           [&](const PlacedCollidable &p) { return p.node == c; });
    if (it != known.end()) {
      out.push_back(*it);
      continue;
    }
    PlacedCollidable placed{c, c->getTranslation(), c->getRotation(), std::nullopt};
    if (const auto was = parked_.find(c.get());
        was != parked_.end() && was->second.owner.lock() == g &&
        same(was->second.written.first, placed.translation) &&
        same(was->second.written.second, placed.rotation)) {
      placed.translation = was->second.translation;
      placed.rotation = was->second.rotation;
      placed.written = was->second.written;
    }
    out.push_back(std::move(placed));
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
  auto it = collections_.find(const_cast<xn::RigidBodyCollection *>(&collection));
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
    state.wake = true;
    state.retryDropped = state.retryDropped || !state.dropped.empty();
    const ColliderFilter filter = colliderFilter(*collection, &state.spaces);
    std::vector<const xn::RigidBody *> surfaceless;
    for (Mapped &m : bodies_) {
      if (m.collection != collection) continue;
      BodyShape shape;
      if (!shapeOf(*m.body, ctx, filter, m.collidables, shape)) {
        surfaceless.push_back(m.body); // only surfaceless collidables are left
        continue;
      }
      if (!backend_->setBodyShape(m.world, m.handle, shape.shape)) continue;
      bodyRefs_.at(m.world).at(m.handle).partNodes = std::move(shape.partNodes);
      m.skippedParts = shape.skippedParts;
    }
    drop(surfaceless, *collection);
    state.dropped.insert(surfaceless.begin(), surfaceless.end());
  }
}

bool PhysicsSystem::same(const SFRotation &a, const SFRotation &b) {
  return a.x == b.x && a.y == b.y && a.z == b.z && a.angle == b.angle;
}

// §37.4.10, §37.4.11: note a write that changes what a body's shape is built
// from, or which collidables the collider lists.
void PhysicsSystem::noteShapeWrite(const X3DNode *node, std::string_view field) {
  if (field == "collidables" || field == "collider") {
    for (auto &[collection, state] : collections_)
      if (collection == node || collection->getCollider().get() == node ||
          std::find(state.spaces.begin(), state.spaces.end(), node) != state.spaces.end())
        state.shapesDirty = true;
    return;
  }
  bool shape = false;
  if (field == "geometry" || field == "massDensityModel")
    shape = sources_.contains(node) || dynamic_cast<const xn::RigidBody *>(node) != nullptr;
  else if (sources_.contains(node))
    // A collidable's enabled has its own rule below. A top-level one's
    // translation and rotation are the step's to write; a nested one's place
    // it in its CollidableOffset.
    shape = dynamic_cast<const xn::X3DNBodyCollidableNode *>(node)
                ? (field == "translation" || field == "rotation") && !topLevel(node)
                : dynamic_cast<const xn::Shape *>(node) == nullptr;
  if (!shape) return;
  touched_.insert(node);
  for (auto &[collection, state] : collections_)
    if (!state.dropped.empty()) state.retryDropped = true;
}

bool PhysicsSystem::topLevel(const X3DNode *collidable) const {
  return std::any_of(bodies_.begin(), bodies_.end(), [&](const Mapped &m) {
    return std::any_of(m.collidables.begin(), m.collidables.end(), [&](const PlacedCollidable &p) {
      return static_cast<const X3DNode *>(p.node.get()) == collidable;
    });
  });
}

// §37.4.10: "Setting new values will cause the objects to be moved to the new
// location and orientation for the start of the next evaluation cycle", and
// a new velocity "will reset the body's velocity for the next presentation
// frame". A write equal to the last reported value is the body's own report.
void PhysicsSystem::onBodyWrite(const FieldAddress &a) {
  std::string_view field = a.field;
  if (field.starts_with("set_")) field.remove_prefix(4);
  noteShapeWrite(a.node, field);
  noteSceneryWrite(a.node, field);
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
  if (m.asleep && !(m.body->getAutoDisable() && m.collection->getAutoDisable())) {
    backend_->setBodyActive(m.world, m.handle, true);
    m.asleep = false;
  }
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
    float kl = m.body->getLinearDampingFactor();
    float ka = m.body->getAngularDampingFactor();
    // The force acts for a whole step. Past the factor that stops the body in
    // one, it would throw a light body back faster than it came.
    if (BodyDynamics d; backend_->getBodyDynamics(m.world, m.handle, d)) {
      const auto h = static_cast<float>(fixedStep_);
      float turn = 0.0f; // at least the largest eigenvalue of the inverse inertia
      for (const auto &row : d.inverseInertia.matrix)
        turn = std::max(turn, std::fabs(row[0]) + std::fabs(row[1]) + std::fabs(row[2]));
      if (kl * d.inverseMass * h > 1.0f) kl = 1.0f / (d.inverseMass * h);
      if (ka * turn * h > 1.0f) ka = 1.0f / (turn * h);
    }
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
  auto physics = std::make_shared<PhysicsSystem>(std::move(options));
  for (X3DNode *n : sensors) physics->attach(n, ctx);
  for (X3DNode *n : collections) physics->attach(n, ctx);
  ctx.addSystem(physics);
  return physics;
}

} // namespace x3d::runtime
