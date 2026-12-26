// Drive §37 rigid-body dynamics through PhysicsBackend and post integrated poses
// as RigidBody events. See docs/wiki/explanation/decisions/0019-physics-seam.md.
#ifndef X3D_RUNTIME_PHYSICS_SYSTEM_HPP
#define X3D_RUNTIME_PHYSICS_SYSTEM_HPP

#include "BodyShape.hpp"
#include "ContactReporter.hpp"
#include "ContactTracker.hpp"
#include "CoreTypes.hpp"
#include "OrderedNodeMap.hpp"
#include "PhysicsBackend.hpp"
#include "X3DSystem.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

class JointDriver;
class Scene;
struct FieldAddress;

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
  /// Keep each tick's contacts for PhysicsSystem::contacts().
  bool reportContacts = false;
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
  explicit PhysicsSystem(std::shared_ptr<PhysicsBackend> backend);

  /// Construct with an engine and a step clock. Throws std::invalid_argument
  /// for fixedStep <= 0, maxSubsteps < 1 or maxFrame < 0.
  explicit PhysicsSystem(PhysicsOptions options);
  ~PhysicsSystem() override;

  /** No-op for unsupported node types or without a backend. */
  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &) override;

private:
  void enroll(xn::RigidBodyCollection *collection, X3DExecutionContext &ctx);
  void retire(X3DNode *node);
  void applyEnabledWrites(X3DExecutionContext &ctx);
  void syncMembers(X3DExecutionContext &ctx);

public:
  /** Clamp long frame gaps and integrate fixed substeps; the first update does not step.
   *  Post poses as RigidBody events to update fields and dispatch ROUTEs. */
  void step(double now, X3DExecutionContext &ctx);

  /** Count the bodies in the simulation: enrolled and enabled. */
  std::size_t bodyCount() const;

  /** Count the joints driven (each supported joint with a resolvable body). */
  std::size_t jointCount() const;

  /**
   * @brief The engine's current state of an enrolled body: pose, velocities
   *        and whether it is awake (§37 autoDisable sleeping).
   * @return std::nullopt when `body` is not simulated (not in an enabled
   *         RigidBodyCollection, disabled, or dropped).
   */
  std::optional<BodyState> bodyState(const xn::RigidBody &body) const;

  /**
   * @brief The pairs of collidables that touched during the last tick, and
   *        those that parted in it, with the strength of each contact.
   * @details Every enabled collection's contacts, whether or not a
   *          CollisionSensor watches them. Two bodies a joint holds do not
   *          collide and have none. Valid until the next tick; empty unless
   *          PhysicsOptions::reportContacts was set.
   */
  const std::vector<BodyContact> &contacts() const;
  /// PhysicsOptions::reportContacts, with an engine to report them.
  bool reportsContacts() const;

  /// The step clock this system was built with.
  double fixedStep() const;
  int maxSubsteps() const;
  double maxFrame() const;
  /// Integrator steps the last tick took (0 when it took none).
  int lastSubstepCount() const;

  /** Count the bodies left out now: their collidables have no surface, or the
   *  engine refused them (world capacity). */
  std::size_t droppedBodyCount() const;

  /** Count enabled CollidableShapes left out of a body's shape or of the scenery:
   *  geometry with no surface (lines, points, empty) or past
   *  kMaxCollisionTriangles. */
  std::size_t skippedCollidableCount() const;

  /** Count contacts skipped because a body has no enrolled scene node. */
  std::size_t unmappedContactCount() const;

  /** Contacts from RigidBodyCollection.set_contacts applied in the last tick
   *  that stepped (§37.4.11); each acts on every step of that tick. */
  std::size_t lastAppliedContactCount() const;

  /** Count set_contacts Contacts left unapplied: no body of the collection
   *  named, a degenerate normal, or no movable body. */
  std::size_t ignoredContactCount() const;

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
    xn::RigidBody *body = nullptr;
    WorldHandle world = kInvalidWorldHandle;
    BodyHandle handle = kInvalidBodyHandle;
    // The values last reported to the node, to tell its own write-back from
    // an author write.
    SFVec3f pos{0, 0, 0};
    SFRotation ori{0, 0, 1, 0};
    SFVec3f lin{0, 0, 0};
    SFVec3f ang{0, 0, 0};
    std::vector<PlacedCollidable> collidables; // the body's geometry and authored offsets
    std::vector<const X3DNode *> sources;      // the nodes its shape was built from
    std::size_t skippedParts = 0;              // collidables left out of its shape
    bool fixed = false;
    // A host pose write on a fixed body, applied kinematically on the next step.
    std::optional<std::pair<SFVec3f, SFRotation>> target;
    bool kinematicMoving = false; // carrying a kinematic velocity this tick
    const xn::RigidBodyCollection *collection = nullptr;
    double still = 0.0;  // seconds spent below the auto-disable speeds
    bool asleep = false; // put to sleep by auto-disable
    BodyConfig config{}; // the fields the engine's body was last built from
  };

  /// A collidable the collection's collider, or a CollisionSensor watching its
  /// bodies, lists while no RigidBody holds it: scenery, at the world
  /// placement its translation and rotation give.
  struct Scenery {
    SFNode node;
    BodyHandle handle = kInvalidBodyHandle; ///< invalid: no shape to collide with
    std::vector<const X3DNode *> sources;
    std::size_t skippedParts = 0;
    bool reshape = true;
    bool moved = false;
    bool moving = false; ///< carrying a kinematic velocity this tick
  };

  /// Per-RigidBodyCollection state beyond its world.
  struct CollectionState {
    WorldHandle world = kInvalidWorldHandle;
    /// The CollisionSpaces under the collider, watched for useGeometry.
    std::vector<const X3DNode *> spaces;
    bool shapesDirty = false;
    /// The bodies field as last enrolled. Compared before each step.
    std::vector<const X3DNode *> listed;
    /// Listed bodies the engine does not hold (droppedBodyCount).
    std::unordered_set<const X3DNode *> dropped;
    /// A dropped body may have a surface now: enroll it again.
    bool retryDropped = false;
    /// What a sleeping body rests on may have changed: wake the collection.
    bool wake = false;
    std::vector<Scenery> scenery;
    /// The latest set_contacts value, applied on each step of the next tick.
    MFNode contacts;
    /// The contact softness last sent to the backend; empty until the first send.
    std::optional<ContactSoftness> contactSoftness;
    /// The gravity, contact response (friction, restitution) and solver
    /// settings last sent to the backend.
    SFVec3f gravity{0, 0, 0};
    std::optional<std::pair<float, float>> response;
    ContactSurface surface;
    std::optional<SolverSettings> solver;
  };

  void syncContactSoftness();
  void syncCollectionSettings();
  void syncBodies(X3DExecutionContext &ctx);
  void syncScenery(X3DExecutionContext &ctx);
  void placeScenery(CollectionState &state, Scenery &s, const ColliderFilter &filter,
                    X3DExecutionContext &ctx);
  void removeScenery(CollectionState &state, const Scenery &s);
  void noteSceneryWrite(const X3DNode *node, std::string_view field);
  static BodyConfig configOf(const xn::RigidBody &b);
  static MassProperties massOf(const xn::RigidBody &body);
  static bool shapeOf(const xn::RigidBody &body, X3DExecutionContext &ctx,
                      const ColliderFilter &filter, const std::vector<PlacedCollidable> &placed,
                      BodyShape &out);
  std::vector<PlacedCollidable> placedCollidables(
      const xn::RigidBody &body, const std::vector<PlacedCollidable> &known) const;
  static bool same(const SFVec3f &a, const SFVec3f &b);
  void applyContacts(const xn::RigidBodyCollection &collection, int planned, bool first);
  void rebuildShapes(X3DExecutionContext &ctx);
  void enrollBody(xn::RigidBodyCollection &collection, CollectionState &state,
                  const SFNode &bodyNode, const ColliderFilter &filter, X3DExecutionContext &ctx);
  void enrollBodies(xn::RigidBodyCollection &collection, CollectionState &state,
                    const ColliderFilter &filter, X3DExecutionContext &ctx);
  void release(const Mapped &m);
  void drop(const std::vector<const xn::RigidBody *> &bodies, const xn::RigidBodyCollection &from);
  void park(const std::vector<PlacedCollidable> &collidables);
  void reindex();
  void wakeCollections();
  static bool same(const SFRotation &a, const SFRotation &b);
  void onBodyWrite(const FieldAddress &a);
  void noteShapeWrite(const X3DNode *node, std::string_view field);
  bool topLevel(const X3DNode *collidable) const;
  void autoDisable(Mapped &m, const SFVec3f &lin, const SFVec3f &ang, double elapsed);
  void applyBodyForces(const Mapped &m);
  static bool isIdentity3x3(const SFMatrix3f &m);

  std::shared_ptr<PhysicsBackend> backend_;
  double fixedStep_;   // PhysicsOptions::fixedStep
  int maxSubsteps_;    // PhysicsOptions::maxSubsteps
  double maxFrame_;    // PhysicsOptions::maxFrame
  int lastSubsteps_ = 0;
  bool writeListener_ = false;
  std::unique_ptr<JointDriver> joints_; // §37 joints of every enrolled collection
  std::vector<Mapped> bodies_;
  // State reads and field writes use the first enrollment when collections share a body.
  std::unordered_map<const X3DNode *, std::size_t> firstBodyIndex_;
  std::unordered_map<X3DNode *, WorldHandle> worlds_;
  /// Every RigidBodyCollection in the scene, enabled or not.
  std::unordered_set<xn::RigidBodyCollection *> members_;
  /// Collections whose enabled was written since the last step, in write order.
  std::vector<xn::RigidBodyCollection *> enabledWrites_;
  // In enrollment order, so a run does not depend on node addresses.
  OrderedNodeMap<xn::RigidBodyCollection, CollectionState> collections_;
  /// The union of every body's shape sources. An address may outlive its node:
  /// a match only makes the step look again.
  std::unordered_set<const X3DNode *> sources_;
  /// Shape sources and bodies written since the last step.
  std::unordered_set<const X3DNode *> touched_;
  /// What the colliders, sensors and bodies list may have changed.
  bool sceneryDirty_ = true;
  /// Every collection's Scenery sources.
  std::unordered_set<const X3DNode *> scenerySources_;
  /// Offsets of collidables whose body left the engine, for when it returns.
  struct Parked {
    std::weak_ptr<X3DNode> owner;
    SFVec3f translation;
    SFRotation rotation;
    std::pair<SFVec3f, SFRotation> written;
  };
  std::unordered_map<const X3DNode *, Parked> parked_;
  std::size_t appliedThisTick_ = 0;
  std::size_t lastAppliedContacts_ = 0;
  std::size_t ignoredContacts_ = 0;
  bool haveLast_ = false;
  double lastNow_ = 0.0;
  double accumulator_ = 0.0;  // leftover sub-fixedStep time carried to next frame
  // Once-per-timestamp step guard (mirrors ScriptSystem's prepareEvents guard).
  bool haveStepped_ = false;
  double steppedAt_ = 0.0;

  /// A body resolved to its scene nodes + a stable enrolment ordinal, keyed by
  /// (world, handle) so contacts (per-world handles) map back to the scene.
  struct BodyRef {
    SFNode bodyNode;    // the RigidBody, for Contact.body1/2; null for Scenery
    std::vector<SFNode> partNodes; // the CollidableShape of each shape part
    std::uint32_t ordinal = 0;  // stable enrolment order -> deterministic pairKey
    // The CollidableShape a contact on part `i` touched (Contact.geometry1/2).
    SFNode part(std::uint32_t i) const;
  };
  std::unordered_map<WorldHandle, std::unordered_map<BodyHandle, BodyRef>> bodyRefs_;
  /// Each world's contacts of the last step, kept while a CollisionSensor or
  /// the tracker listens: the engine does not report those of sleeping bodies again.
  std::unordered_map<WorldHandle, std::vector<ContactPoint>> resting_;
  std::uint32_t nextOrdinal_ = 0;
  ContactReporter reporter_;
  std::optional<ContactTracker> tracker_; // with PhysicsOptions::reportContacts
  std::size_t unmappedContacts_ = 0;  // contacts whose body wasn't enrolled
};

/// §37: attach a PhysicsSystem for every RigidBodyCollection in
/// `scene` (CollisionSensors first, so contact reporting is ready for the first
/// step) and add it to `ctx`, so a RigidBodyCollection that joins the scene
/// later is simulated too. Returns null, attaching nothing, when
/// `options.backend` is null.
/// RuntimeSession calls this for SessionOptions::physics.
std::shared_ptr<PhysicsSystem> attachPhysics(Scene &scene, X3DExecutionContext &ctx,
                                             PhysicsOptions options);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_SYSTEM_HPP
