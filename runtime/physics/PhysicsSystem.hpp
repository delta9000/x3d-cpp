// Drive §37 rigid-body dynamics through PhysicsBackend and post integrated poses
// as RigidBody events. See docs/wiki/explanation/decisions/0019-physics-seam.md.
#ifndef X3D_RUNTIME_PHYSICS_SYSTEM_HPP
#define X3D_RUNTIME_PHYSICS_SYSTEM_HPP

#include "JointDriver.hpp"
#include "PhysicsBackend.hpp"

#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/X3DNBodyCollidableNode.hpp"
#include "Interpolation.hpp"
#include "x3d/nodes/Cone.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "ContactReporter.hpp"
#include "x3d/nodes/Sphere.hpp"

#include <algorithm>
#include <any>
#include <cstdint>
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::runtime {

using namespace x3d::core;
namespace xn = x3d::nodes;

/** Inert without a backend. */
class PhysicsSystem : public System {
public:
  /**
   * @brief Construct with the backend engine (null -> inert).
   * @param backend The physics solver implementation. Shared so a test can hold
   *        it and so the System retains it for the worlds' lifetime.
   */
  explicit PhysicsSystem(std::shared_ptr<PhysicsBackend> backend)
      : backend_(std::move(backend)) {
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
      }));
    }
    if (auto *sensor = dynamic_cast<xn::CollisionSensor *>(node)) {
      reporter_.addSensor(sensor);
      return;
    }
    auto *collection = dynamic_cast<xn::RigidBodyCollection *>(node);
    if (!collection) return;
    if (!collection->getEnabled()) return;

    WorldHandle world = backend_->createWorld(collection->getGravity());
    if (world == kInvalidWorldHandle) return;
    worlds_[collection] = world;

    // RigidBody* -> BodyHandle, for resolving joints' body1/body2 below. Scoped
    // to this collection (each world owns its own bodies + joints).
    std::unordered_map<const xn::RigidBody *, BodyHandle> handleFor;

    for (const auto &bodyNode : collection->getBodies()) {
      auto *body = dynamic_cast<xn::RigidBody *>(bodyNode.get());
      if (!body) continue;

      // §37: a RigidBody with enabled=FALSE "is not part of the calculations."
      // Exclude it from the simulation entirely (it keeps its authored pose).
      if (!body->getEnabled()) continue;

      ShapeDesc shape;
      SFNode collidableShape;
      if (body->getGeometry().empty()) {
        // §37.4.10: geometry only says how the body collides; without it the
        // body still moves under the collection's forces. Its mass shape is
        // the massDensityModel primitive, or a unit sphere.
        shape = massShape(*body);
        shape.collides = false;
      } else if (!shapeForBody(*body, shape, collidableShape)) {
        // Count unsupported bodies for droppedBodyCount().
        ++droppedBodies_;
        std::cerr << "[PhysicsSystem] RigidBody has no supported collidable "
                     "shape (Box/Sphere/Cylinder/Cone); excluding body from "
                     "simulation (droppedBodyCount="
                  << droppedBodies_ << ")\n";
        continue;
      }

      MassProperties mp;
      mp.mass = body->getMass();
      const SFMatrix3f inertia = body->getInertia();
      if (!isIdentity3x3(inertia)) {
        mp.overrideInertia = true;
        mp.inertia = inertia;
      }
      mp.centerOfMass = body->getCenterOfMass();
      BodyHandle handle = backend_->addBody(
          world, shape, mp, body->getFixed(), body->getPosition(),
          body->getOrientation(), body->getLinearVelocity(),
          body->getAngularVelocity());
      if (handle == kInvalidBodyHandle) continue;
      // §37 useGlobalGravity: FALSE -> the body ignores the collection's gravity.
      backend_->setGravityFactor(world, handle,
                                 body->getUseGlobalGravity() ? 1.0f : 0.0f);
      // §37 autoDisable: FALSE (the default) -> the body never sleeps.
      backend_->setBodyAllowSleeping(world, handle, body->getAutoDisable());
      Mapped mapped{body, world, handle, body->getPosition(), body->getOrientation(),
                    body->getLinearVelocity(), body->getAngularVelocity(), {}};
      for (const auto &g : body->getGeometry())
        if (auto *c = dynamic_cast<xn::X3DNBodyCollidableNode *>(g.get()))
          mapped.collidables.push_back(Placed{c, c->getTranslation(), c->getRotation()});
      bodies_.push_back(std::move(mapped));
      handleFor.emplace(body, handle);
      // Record the resolution so drained contacts (world,handle) map back to the
      // scene nodes, with a stable ordinal for deterministic contact ordering.
      bodyRef_[{world, handle}] =
          BodyRef{bodyNode, collidableShape, nextOrdinal_++};
    }

    // §37 RigidBodyCollection auto-disable: autoDisable gates whether anything in
    // this world may sleep; disableTime / disableLinearSpeed tune Jolt's
    // world-wide sleep thresholds (Jolt has no per-body equivalent, so the
    // collection's values apply to the whole world). disableAngularSpeed has no
    // world-wide Jolt counterpart and stays deferred (see CONF-RBP-DAMP).
    const double disableTime = collection->getDisableTime();
    const float disableLinSpeed = collection->getDisableLinearSpeed();
    backend_->setSleepSettings(
        world, collection->getAutoDisable(),
        disableTime > 0.0 ? static_cast<float>(disableTime) : -1.0f,
        disableLinSpeed > 0.0f ? disableLinSpeed : -1.0f);

    // Joints require every body in the collection to exist.
    joints_->attach(collection->getJoints(), world, handleFor);

    // §37 contact-response params: appliedParameters selects which response
    // params the solver applies — FRICTION_COEFFICIENT-2 gates
    // frictionCoefficients, BOUNCE gates bounce (default ["BOUNCE"]).
    // A selected param overrides the engine default even when its value is 0
    // (an explicit author choice); an unselected param stays -1 (engine default
    // left untouched). Scalar friction uses .x; anisotropic .y is unsupported.
    // Unsupported response parameters retain backend defaults.
    float contactFriction = -1.0f, contactRestitution = -1.0f;
    if (auto *cc =
            dynamic_cast<xn::CollisionCollection *>(collection->getCollider().get())) {
      const auto ap = cc->getAppliedParameters();
      const bool useFriction =
          std::find(ap.begin(), ap.end(),
                    AppliedParametersChoices::FRICTION_COEFFICIENT_2) != ap.end();
      const bool useBounce = std::find(ap.begin(), ap.end(),
                                       AppliedParametersChoices::BOUNCE) != ap.end();
      if (useFriction) contactFriction = cc->getFrictionCoefficients().x;
      if (useBounce) contactRestitution = cc->getBounce();
    }
    backend_->setContactResponse(world, contactFriction, contactRestitution);

    // §37 solver tuning: map the collection's solver fields onto the backend.
    // Each field is sent only when it differs from the §37 default — at the spec
    // defaults every field stays at its sentinel and the backend's own solver
    // settings are left untouched (spec-default behavior is preserved). Fields
    // with no backend equivalent (constantForceMix, preferAccuracy) are
    // deliberately not carried across the seam (CONF-RBP-SOLVER).
    SolverSettings solver;
    if (collection->getIterations() !=
        xn::RigidBodyCollection::getDefaultIterations())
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
    backend_->setSolverSettings(world, solver);
  }

  void detach(X3DNode *node, X3DExecutionContext &) override {
    if (auto *sensor = dynamic_cast<xn::CollisionSensor *>(node))
      reporter_.removeSensor(sensor);
    WorldHandle world = kInvalidWorldHandle;
    if (auto it = worlds_.find(node); it != worlds_.end()) {
      world = it->second;
      worlds_.erase(it);
      if (joints_) joints_->detachWorld(world);
    }
    bodies_.erase(std::remove_if(bodies_.begin(), bodies_.end(), [&](const Mapped &m) {
      return m.body == node || (world != kInvalidWorldHandle && m.world == world);
    }), bodies_.end());
    for (auto it = bodyRef_.begin(); it != bodyRef_.end();) {
      if (it->second.bodyNode.get() == node ||
          (world != kInvalidWorldHandle && it->first.first == world))
        it = bodyRef_.erase(it);
      else ++it;
    }
  }

  /** Clamp long frame gaps and integrate fixed substeps; the first update does not step.
   *  Post poses as RigidBody events to update fields and dispatch ROUTEs. */
  void step(double now, X3DExecutionContext &ctx) {
    if (!backend_ || bodies_.empty()) return;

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
    if (dt <= 0.0) return;  // no time elapsed yet (first frame) -> nothing to do
    // Bound a huge first/paused frame so the accumulator can't explode.
    if (dt > kMaxFrame) dt = kMaxFrame;

    // Fixed-timestep substepping: integrate the elapsed dt in kFixedStep chunks
    // (plus the leftover from prior frames). This makes the result independent of
    // the caller's fps and keeps it deterministic — the integrator always sees
    // the same fixed dt regardless of frame cadence. Each distinct world is
    // stepped the same number of substeps.
    accumulator_ += dt;
    int substeps = 0;
    while (accumulator_ >= kFixedStep && substeps < kMaxSubsteps) {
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
          backend_->step(m.world, kFixedStep);
          lastWorld = m.world;
        }
      }
      accumulator_ -= kFixedStep;
      ++substeps;
    }
    if (substeps == 0) return;  // not enough time accumulated to take a step yet

    // Write back each body's integrated pose and changed velocities: they
    // write the RigidBody's own fields and fan out along the author ROUTEs to
    // the Transforms. An author write already reached the backend through
    // onBodyWrite, so the integrated pose starts from it.
    for (auto &m : bodies_) {
      SFVec3f pos{0, 0, 0}, lin{0, 0, 0}, ang{0, 0, 0};
      SFRotation ori{0, 0, 1, 0};
      backend_->getBodyTransform(m.world, m.handle, pos, ori);
      backend_->getBodyVelocity(m.world, m.handle, lin, ang);
      m.pos = pos;
      m.ori = ori;
      ctx.postEvent(m.body, "position", std::any(pos));
      ctx.postEvent(m.body, "orientation", std::any(ori));
      if (!same(lin, m.lin)) {
        m.lin = lin;
        ctx.postEvent(m.body, "linearVelocity", std::any(lin));
      }
      if (!same(ang, m.ang)) {
        m.ang = ang;
        ctx.postEvent(m.body, "angularVelocity", std::any(ang));
      }
      // §37.3.1: each collidable sits at its authored offset from the body's
      // centre, so the rendered geometry follows the body.
      const Quat q = quatFromRotation(ori);
      for (const auto &c : m.collidables) {
        const Quat v = quatMul(quatMul(q, Quat{c.translation.x, c.translation.y, c.translation.z, 0}),
                               Quat{-q.x, -q.y, -q.z, q.w});
        const SFVec3f at{pos.x + float(v.x), pos.y + float(v.y), pos.z + float(v.z)};
        const SFRotation turn = rotationFromQuat(quatMul(q, quatFromRotation(c.rotation)));
        if (!same(at, c.node->getTranslation()))
          ctx.postEvent(c.node, "translation", std::any(at));
        if (!same(turn, c.node->getRotation()))
          ctx.postEvent(c.node, "rotation", std::any(turn));
      }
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
        rc.geometry1 = a->second.shapeNode;
        rc.geometry2 = b->second.shapeNode;
        rc.position = cp.position;
        rc.normal = cp.normal;
        rc.depth = cp.depth;
        const std::uint32_t oa = a->second.ordinal;
        const std::uint32_t ob = b->second.ordinal;
        rc.pairKey = (std::uint64_t(std::min(oa, ob)) << 32) | std::max(oa, ob);
        resolved.push_back(std::move(rc));
      }
    }
    reporter_.report(resolved, ctx);
  }

  std::size_t bodyCount() const { return bodies_.size(); }

  /** Count the joints driven (each supported joint with a resolvable body). */
  std::size_t jointCount() const { return joints_ ? joints_->jointCount() : 0; }

  /**
   * @brief Whether the enrolled body at `index` is awake (observable sleeping).
   * @details Exposes the backend's §37 autoDisable sleeping state so a consumer
   *          (or test) can tell a resting body that is asleep from one that keeps
   *          integrating. Out-of-range -> true.
   */
  bool isBodyActive(std::size_t index) const {
    if (!backend_ || index >= bodies_.size()) return true;
    const Mapped &m = bodies_[index];
    return backend_->isBodyActive(m.world, m.handle);
  }

  /** Count bodies skipped because their collision geometry is unsupported. */
  std::size_t droppedBodyCount() const { return droppedBodies_; }

  /** Count contacts skipped because a body has no enrolled scene node. */
  std::size_t unmappedContactCount() const { return unmappedContacts_; }

private:
  /// A body's collidable and its authored offset from the body's centre.
  struct Placed {
    xn::X3DNBodyCollidableNode *node;
    SFVec3f translation;
    SFRotation rotation;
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
    std::vector<Placed> collidables; // the body's geometry and authored offsets
  };

  static bool same(const SFVec3f &a, const SFVec3f &b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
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
    const bool pose = field == "position" || field == "orientation";
    const bool velocity = field == "linearVelocity" || field == "angularVelocity";
    if (!pose && !velocity) return;
    for (auto &m : bodies_) {
      if (m.body != a.node) continue;
      if (pose && (!same(m.body->getPosition(), m.pos) || !same(m.body->getOrientation(), m.ori))) {
        m.pos = m.body->getPosition();
        m.ori = m.body->getOrientation();
        backend_->setBodyTransform(m.world, m.handle, m.pos, m.ori);
      }
      if (velocity && (!same(m.body->getLinearVelocity(), m.lin) ||
                       !same(m.body->getAngularVelocity(), m.ang))) {
        m.lin = m.body->getLinearVelocity();
        m.ang = m.body->getAngularVelocity();
        backend_->setBodyVelocity(m.world, m.handle, m.lin, m.ang);
      }
      return;
    }
  }

  /// The fixed integrator timestep (deterministic, fps-independent).
  static constexpr double kFixedStep = 1.0 / 60.0;
  /// Cap on one frame's elapsed dt so a long/paused frame can't explode the
  /// accumulator (it would otherwise queue a huge burst of substeps).
  static constexpr double kMaxFrame = 0.25;
  /// Hard cap on substeps per frame (belt-and-braces with kMaxFrame).
  static constexpr int kMaxSubsteps = 16;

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

  /** Use the first supported CollidableShape; return false if none is found. */
  // §37.4.10 massDensityModel: a Box, Sphere or Cylinder describing the mass
  // distribution; anything else is a unit sphere.
  static ShapeDesc massShape(const xn::RigidBody &body) {
    X3DNode *model = body.getMassDensityModel().get();
    if (auto *box = dynamic_cast<xn::Box *>(model)) {
      const SFVec3f s = box->getSize();
      return ShapeDesc::box(SFVec3f{s.x * 0.5f, s.y * 0.5f, s.z * 0.5f});
    }
    if (auto *sphere = dynamic_cast<xn::Sphere *>(model))
      return ShapeDesc::sphere(sphere->getRadius());
    if (auto *cyl = dynamic_cast<xn::Cylinder *>(model))
      return ShapeDesc::cylinder(cyl->getRadius(), cyl->getHeight() * 0.5f);
    return ShapeDesc::sphere(1.0f);
  }

  static bool shapeForBody(const xn::RigidBody &body, ShapeDesc &out,
                           SFNode &outShape) {
    for (const auto &geomNode : body.getGeometry()) {
      auto *collidable = dynamic_cast<xn::CollidableShape *>(geomNode.get());
      if (!collidable) continue;
      auto *shapeNode = dynamic_cast<xn::Shape *>(collidable->getShape().get());
      if (!shapeNode) continue;
      X3DNode *geom = shapeNode->getGeometry().get();
      if (auto *box = dynamic_cast<xn::Box *>(geom)) {
        const SFVec3f s = box->getSize();
        out = ShapeDesc::box(SFVec3f{s.x * 0.5f, s.y * 0.5f, s.z * 0.5f});
        outShape = geomNode;
        return true;
      }
      if (auto *sphere = dynamic_cast<xn::Sphere *>(geom)) {
        out = ShapeDesc::sphere(sphere->getRadius());
        outShape = geomNode;
        return true;
      }
      if (auto *cyl = dynamic_cast<xn::Cylinder *>(geom)) {
        out = ShapeDesc::cylinder(cyl->getRadius(), cyl->getHeight() * 0.5f);
        outShape = geomNode;
        return true;
      }
      if (auto *cone = dynamic_cast<xn::Cone *>(geom)) {
        // Jolt has no cone primitive; use the cone's analytic AABB as a Box
        // collider (bottomRadius × height × bottomRadius). Approximate but keeps
        // the body in the simulation instead of dropping it.
        const float r = cone->getBottomRadius();
        out = ShapeDesc::box(SFVec3f{r, cone->getHeight() * 0.5f, r});
        outShape = geomNode;
        return true;
      }
    }
    return false;
  }

  std::shared_ptr<PhysicsBackend> backend_;
  bool writeListener_ = false;
  std::unique_ptr<JointDriver> joints_; // §37 joints of every enrolled collection
  std::vector<Mapped> bodies_;
  std::unordered_map<X3DNode *, WorldHandle> worlds_;
  std::size_t droppedBodies_ = 0;  // excluded for unsupported collidable geometry
  bool haveLast_ = false;
  double lastNow_ = 0.0;
  double accumulator_ = 0.0;  // leftover sub-kFixedStep time carried to next frame
  // Once-per-timestamp step guard (mirrors ScriptSystem's prepareEvents guard).
  bool haveStepped_ = false;
  double steppedAt_ = 0.0;

  /// A body resolved to its scene nodes + a stable enrolment ordinal, keyed by
  /// (world, handle) so contacts (per-world handles) map back to the scene.
  struct BodyRef {
    SFNode bodyNode;    // the RigidBody, as an SFNode (for Contact.body1/2)
    SFNode shapeNode;   // its CollidableShape (for Contact.geometry1/2)
    std::uint32_t ordinal = 0;  // stable enrolment order -> deterministic pairKey
  };
  std::map<std::pair<WorldHandle, BodyHandle>, BodyRef> bodyRef_;
  std::uint32_t nextOrdinal_ = 0;
  ContactReporter reporter_;
  std::size_t unmappedContacts_ = 0;  // contacts whose body wasn't enrolled
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_SYSTEM_HPP
