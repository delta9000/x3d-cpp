// Drive §37 rigid-body dynamics through PhysicsBackend and post integrated poses
// as RigidBody events. See docs/wiki/explanation/decisions/0019-physics-seam.md.
#ifndef X3D_RUNTIME_PHYSICS_SYSTEM_HPP
#define X3D_RUNTIME_PHYSICS_SYSTEM_HPP

#include "BodyShape.hpp"
#include "ContactSolver.hpp"
#include "JointDriver.hpp"
#include "PhysicsBackend.hpp"

#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/X3DNBodyCollidableNode.hpp"
#include "Interpolation.hpp"
#include "MeshBuilder.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "x3d/nodes/Contact.hpp"
#include "ContactReporter.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

namespace xn = x3d::nodes;

/// The engine and the fixed-step clock of a PhysicsSystem
/// (SessionOptions::physics).
struct PhysicsOptions {
  /// The engine. Null: no physics is attached.
  std::shared_ptr<PhysicsBackend> backend;
  /// The integrator step in seconds. Each tick integrates the elapsed time in
  /// steps of exactly this length; the remainder carries to the next tick.
  double fixedStep = 1.0 / 60.0;
  /// The most steps one tick takes; time beyond them is dropped.
  int maxSubsteps = 16;
  /// The longest elapsed time one tick integrates (a paused or stalled host
  /// does not queue a burst of steps).
  double maxFrame = 0.25;
};

/// A rigid body's state as the engine holds it now.
struct BodyState {
  SFVec3f position{0, 0, 0};
  SFRotation orientation{0, 0, 1, 0};
  SFVec3f linearVelocity{0, 0, 0};
  SFVec3f angularVelocity{0, 0, 0};
  bool awake = true; ///< false while the engine has put the body to sleep
};

/** Inert without a backend. */
class PhysicsSystem : public System {
public:
  /**
   * @brief Construct with the backend engine (null -> inert).
   * @param backend The physics solver implementation. Shared so a test can hold
   *        it and so the System retains it for the worlds' lifetime.
   */
  explicit PhysicsSystem(std::shared_ptr<PhysicsBackend> backend)
      : PhysicsSystem(PhysicsOptions{std::move(backend)}) {}

  /// Construct with an engine and a step clock. Throws std::invalid_argument
  /// for fixedStep <= 0, maxSubsteps < 1 or maxFrame < 0.
  explicit PhysicsSystem(PhysicsOptions options)
      : backend_(std::move(options.backend)), fixedStep_(options.fixedStep),
        maxSubsteps_(options.maxSubsteps), maxFrame_(options.maxFrame) {
    if (!(fixedStep_ > 0.0) || maxSubsteps_ < 1 || !(maxFrame_ >= 0.0))
      throw std::invalid_argument("PhysicsOptions: fixedStep must be > 0, maxSubsteps >= 1 "
                                  "and maxFrame >= 0");
    if (backend_) joints_ = std::make_unique<JointDriver>(*backend_);
  }

  /** No-op for unsupported node types or without a backend. */
  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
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

  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (auto *sensor = dynamic_cast<xn::CollisionSensor *>(node))
      reporter_.removeSensor(sensor);
    if (auto *collection = dynamic_cast<xn::RigidBodyCollection *>(node)) {
      members_.erase(collection);
      std::erase(enabledWrites_, collection);
    }
    retire(node);
  }

private:
  // Build `collection`'s world, bodies and joints in the engine.
  void enroll(xn::RigidBodyCollection *collection, X3DExecutionContext &ctx) {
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
  void retire(X3DNode *node) {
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
  void applyEnabledWrites(X3DExecutionContext &ctx) {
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

public:
  /** Clamp long frame gaps and integrate fixed substeps; the first update does not step.
   *  Post poses as RigidBody events to update fields and dispatch ROUTEs. */
  void step(double now, X3DExecutionContext &ctx) {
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

  /** Count the bodies in the simulation: enrolled and enabled. */
  std::size_t bodyCount() const {
    return static_cast<std::size_t>(std::count_if(
        bodies_.begin(), bodies_.end(), [](const Mapped &m) { return m.config.enabled; }));
  }

  /** Count the joints driven (each supported joint with a resolvable body). */
  std::size_t jointCount() const { return joints_ ? joints_->jointCount() : 0; }

  /**
   * @brief The engine's current state of an enrolled body: pose, velocities
   *        and whether it is awake (§37 autoDisable sleeping).
   * @return std::nullopt when `body` is not simulated (not in an enabled
   *         RigidBodyCollection, disabled, or dropped).
   */
  std::optional<BodyState> bodyState(const xn::RigidBody &body) const {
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

  /// The step clock this system was built with.
  double fixedStep() const { return fixedStep_; }
  int maxSubsteps() const { return maxSubsteps_; }
  double maxFrame() const { return maxFrame_; }
  /// Integrator steps the last tick took (0 when it took none).
  int lastSubstepCount() const { return lastSubsteps_; }

  /** Count bodies skipped: unsupported collision geometry, or the engine
   *  refused them (world capacity). */
  std::size_t droppedBodyCount() const { return droppedBodies_; }

  /** Count enabled CollidableShapes left out of an enrolled body's shape:
   *  geometry with no surface (lines, points, empty) or past
   *  kMaxCollisionTriangles. */
  std::size_t skippedCollidableCount() const { return skippedParts_; }

  /** Count contacts skipped because a body has no enrolled scene node. */
  std::size_t unmappedContactCount() const { return unmappedContacts_; }

  /** Contacts from RigidBodyCollection.set_contacts applied in the last tick
   *  that stepped (§37.4.11); each acts on every step of that tick. */
  std::size_t lastAppliedContactCount() const { return lastAppliedContacts_; }

  /** Count set_contacts Contacts left unapplied: no body of the collection
   *  named, a degenerate normal, or no movable body. */
  std::size_t ignoredContactCount() const { return ignoredContacts_; }

private:
  /// A body's fields that describe it to the engine beyond its pose and
  /// velocities; the step reads forces, damping and autoDisable as it goes.
  struct BodyConfig {
    bool enabled = true;
    bool fixed = false;
    bool useGlobalGravity = true;
    float mass = 1.0f;
    SFMatrix3f inertia{};
    SFVec3f centerOfMass{0, 0, 0};
    const X3DNode *massDensityModel = nullptr;
    std::vector<const X3DNode *> geometry;
    bool operator==(const BodyConfig &) const = default;
  };
  /// Per-enrolled-body mapping: the RigidBody node and its backend handles.
  struct Mapped {
    xn::RigidBody *body;
    WorldHandle world;
    BodyHandle handle;
    // The values last reported to the node, to tell its own write-back from
    // an author write.
    SFVec3f pos{0, 0, 0};
    SFRotation ori{0, 0, 1, 0};
    SFVec3f lin{0, 0, 0};
    SFVec3f ang{0, 0, 0};
    std::vector<PlacedCollidable> collidables; // the body's geometry and authored offsets
    bool fixed = false;
    // A host pose write on a fixed body, applied kinematically on the next step.
    std::optional<std::pair<SFVec3f, SFRotation>> target;
    bool kinematicMoving = false; // carrying a kinematic velocity this tick
    const xn::RigidBodyCollection *collection = nullptr;
    double still = 0.0;  // seconds spent below the auto-disable speeds
    bool asleep = false; // put to sleep by auto-disable
    BodyConfig config{}; // the fields the engine's body was last built from
  };

  /// Per-RigidBodyCollection state beyond its world.
  struct CollectionState {
    WorldHandle world = kInvalidWorldHandle;
    /// The CollisionSpaces under the collider, watched for useGeometry.
    std::vector<const X3DNode *> spaces;
    bool shapesDirty = false;
    /// The latest set_contacts value, applied on each step of the next tick.
    MFNode contacts;
    /// The contact softness last sent to the backend; empty until the first send.
    std::optional<ContactSoftness> contactSoftness;
    /// The gravity, contact response (friction, restitution) and solver
    /// settings last sent to the backend.
    SFVec3f gravity{0, 0, 0};
    std::optional<std::pair<float, float>> response;
    std::optional<SolverSettings> solver;
  };

  // §37.4.4, §37.4.11: the engine's contacts are softened by the collider's
  // softnessConstantForceMix / softnessErrorCorrection when its
  // appliedParameters selects CONSTANT_FORCE / ERROR_REDUCTION, and by the
  // collection's constantForceMix / errorCorrection otherwise; the
  // collection's maxCorrectionSpeed caps the correction. Sent when they
  // change, so run-time writes take effect on the next step.
  void syncContactSoftness() {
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
  void syncCollectionSettings() {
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
  void syncBodies(X3DExecutionContext &ctx) {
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

  static BodyConfig configOf(const xn::RigidBody &b) {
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
  static MassProperties massOf(const xn::RigidBody &body) {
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
  static bool shapeOf(const xn::RigidBody &body, X3DExecutionContext &ctx,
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
  static std::vector<PlacedCollidable> placedCollidables(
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

  static bool same(const SFVec3f &a, const SFVec3f &b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
  }

  // §37.4.11: resolve the collection's pending Contacts to its bodies and
  // apply them as impulses before this step. A body outside the collection
  // (or none) is the immovable world.
  void applyContacts(const xn::RigidBodyCollection &collection, int planned, bool first) {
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
  void rebuildShapes(X3DExecutionContext &ctx) {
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
  static bool same(const SFRotation &a, const SFRotation &b) {
    return a.x == b.x && a.y == b.y && a.z == b.z && a.angle == b.angle;
  }

  // §37.4.10: "Setting new values will cause the objects to be moved to the new
  // location and orientation for the start of the next evaluation cycle", and
  // a new velocity "will reset the body's velocity for the next presentation
  // frame". A write equal to the last reported value is the body's own report.
  void onBodyWrite(const FieldAddress &a) {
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
  void autoDisable(Mapped &m, const SFVec3f &lin, const SFVec3f &ang, double elapsed) {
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
  void applyBodyForces(const Mapped &m) {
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
  static bool isIdentity3x3(const SFMatrix3f &m) {
    for (int r = 0; r < 3; ++r)
      for (int c = 0; c < 3; ++c)
        if (m.matrix[r][c] != (r == c ? 1.0f : 0.0f)) return false;
    return true;
  }

  std::shared_ptr<PhysicsBackend> backend_;
  double fixedStep_;   // PhysicsOptions::fixedStep
  int maxSubsteps_;    // PhysicsOptions::maxSubsteps
  double maxFrame_;    // PhysicsOptions::maxFrame
  int lastSubsteps_ = 0;
  bool writeListener_ = false;
  std::unique_ptr<JointDriver> joints_; // §37 joints of every enrolled collection
  std::vector<Mapped> bodies_;
  // Field writes resolve to the first enrollment when collections share a body.
  std::unordered_map<const X3DNode *, std::size_t> firstBodyIndex_;
  std::unordered_map<X3DNode *, WorldHandle> worlds_;
  /// Every RigidBodyCollection in the scene, enabled or not.
  std::unordered_set<xn::RigidBodyCollection *> members_;
  /// Collections whose enabled was written since the last step, in write order.
  std::vector<xn::RigidBodyCollection *> enabledWrites_;
  std::unordered_map<const xn::RigidBodyCollection *, CollectionState> collections_;
  std::size_t appliedThisTick_ = 0;
  std::size_t lastAppliedContacts_ = 0;
  std::size_t ignoredContacts_ = 0;
  std::size_t droppedBodies_ = 0;  // excluded for unsupported collidable geometry
  std::size_t skippedParts_ = 0;   // collidables left out of their body's shape
  bool haveLast_ = false;
  double lastNow_ = 0.0;
  double accumulator_ = 0.0;  // leftover sub-fixedStep time carried to next frame
  // Once-per-timestamp step guard (mirrors ScriptSystem's prepareEvents guard).
  bool haveStepped_ = false;
  double steppedAt_ = 0.0;

  /// A body resolved to its scene nodes + a stable enrolment ordinal, keyed by
  /// (world, handle) so contacts (per-world handles) map back to the scene.
  struct BodyRef {
    SFNode bodyNode;    // the RigidBody, as an SFNode (for Contact.body1/2)
    std::vector<SFNode> partNodes; // the CollidableShape of each shape part
    std::uint32_t ordinal = 0;  // stable enrolment order -> deterministic pairKey
    // The CollidableShape a contact on part `i` touched (Contact.geometry1/2).
    SFNode part(std::uint32_t i) const {
      if (partNodes.empty()) return nullptr;
      return partNodes[std::min<std::size_t>(i, partNodes.size() - 1)];
    }
  };
  std::map<std::pair<WorldHandle, BodyHandle>, BodyRef> bodyRef_;
  std::uint32_t nextOrdinal_ = 0;
  ContactReporter reporter_;
  std::size_t unmappedContacts_ = 0;  // contacts whose body wasn't enrolled
};

/// §37: attach a PhysicsSystem for every RigidBodyCollection in
/// `scene` (CollisionSensors first, so contact reporting is ready for the first
/// step) and add it to `ctx`. Returns null, attaching nothing, when
/// `options.backend` is null or the scene has no RigidBodyCollection.
/// RuntimeSession calls this for SessionOptions::physics.
inline std::shared_ptr<PhysicsSystem> attachPhysics(Scene &scene, X3DExecutionContext &ctx,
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

#endif // X3D_RUNTIME_PHYSICS_SYSTEM_HPP
