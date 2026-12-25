// §37 rigid joints: build each joint's backend constraint, track run-time field
// changes, apply the forces the engine does not model (SliderJoint.sliderForce,
// MotorJoint torques) and compute the joints' output fields from body poses.
// See docs/wiki/reference/subsystems/physics.md.
#ifndef X3D_RUNTIME_PHYSICS_JOINT_DRIVER_HPP
#define X3D_RUNTIME_PHYSICS_JOINT_DRIVER_HPP

#include "PhysicsBackend.hpp"

#include <cstddef>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::nodes {
class RigidBody;
class RigidBodyCollection;
}

namespace x3d::runtime {

class X3DExecutionContext;

namespace joint_math {
struct Q;
struct Pose;
struct V {
  double x = 0, y = 0, z = 0;
};
} // namespace joint_math

/** Drives the joints of every RigidBodyCollection a PhysicsSystem enrols. */
class JointDriver {
public:
  explicit JointDriver(PhysicsBackend &backend);
  JointDriver(const JointDriver &);
  JointDriver(JointDriver &&) noexcept;
  ~JointDriver();

  /** The engine body behind a RigidBody of `world`, before attach() or while it runs. */
  void addBody(WorldHandle world, const x3d::nodes::RigidBody *body, BodyHandle handle);

  /** The body left the engine: the joints on it hold nothing. */
  void removeBody(WorldHandle world, const x3d::nodes::RigidBody *body);

  /** Drive the joints of `collection`, those it lists now and those it gains later. */
  void attach(const x3d::nodes::RigidBodyCollection &collection, WorldHandle world);

  /** Forget every joint of `world`. */
  void detachWorld(WorldHandle world);

  /** Follow each collection's joints field and apply run-time joint field
   *  changes to the backend constraints. */
  void syncParameters();

  /** Apply SliderJoint.sliderForce and MotorJoint torques for one substep. */
  void applyForces();

  /** Post each joint's requested output fields that changed. */
  void postOutputs(X3DExecutionContext &ctx);

  /** A force and torque the joints add to one body this substep. */
  struct Push {
    joint_math::V force, torque;
  };

  /** Forces and torques the joints add to `body` this substep. */
  bool take(WorldHandle world, BodyHandle body, x3d::core::SFVec3f &force,
            x3d::core::SFVec3f &torque);
  /** Drop what no enrolled body took (call after each substep's forces). */
  void clearPushes();

  /** The joints that hold or push a simulated body. */
  std::size_t jointCount() const;

private:
  struct Rec;

  struct Collection {
    const x3d::nodes::RigidBodyCollection *node;
    WorldHandle world;
    std::vector<const x3d::nodes::X3DNode *> listed; // the joints field as last read
    std::unordered_map<const x3d::nodes::RigidBody *, BodyHandle> handles;
  };

  Collection &collectionOf(WorldHandle world);
  const Collection *findCollection(WorldHandle world) const;

  /** Match the records of `c` with its joints field. `initial`: nothing has
   *  stepped, so the bodies are at their authored poses. */
  void syncJoints(Collection &c, bool initial);

  /** Look up the joint's bodies. False when it holds nothing: a body it names
   *  is not simulated, or it names none. */
  bool resolve(Rec &rec) const;

  /** Build the joint's constraint from rec.pose1 and rec.pose2. */
  void hold(Rec &rec);
  void letGo(Rec &rec);

  /** The ConstraintDesc the joint's current fields describe. */
  ConstraintDesc describe(const Rec &rec) const;

  /** Take the joint frame from the joint's fields and the stored poses. */
  void captureFrame(Rec &rec);

  /** Motor axis `i` in world space now (axes 1 and 2 ride body1, 3 rides body2). */
  joint_math::V motorAxisWorld(const Rec &rec, int i) const;
  /** Motor axis `i` in world space for the given poses. */
  static joint_math::V motorAxisAt(const Rec &rec, int i, const joint_math::Pose &p1,
                                   const joint_math::Pose &p2);

  static joint_math::V sliderAnchor(const Rec &rec);
  joint_math::Pose authoredPose(const x3d::core::SFNode &n, BodyHandle h) const;

  joint_math::Pose currentPose(BodyHandle h, WorldHandle world) const;
  joint_math::Q currentQ(BodyHandle h, WorldHandle world) const;

  void captureCurrentPoses(Rec &rec);

  void push(WorldHandle world, BodyHandle h, joint_math::V f, joint_math::V t);

  // §37.3.3: "ALL" anywhere updates every output; otherwise "NONE" (or an
  // empty list) updates none and the other values are ignored.
  static bool has(const std::vector<std::string> &fo, const char *value);
  static bool wantsAny(const Rec &rec);
  static bool wants(const Rec &rec, const char *field);

  void emitFloat(X3DExecutionContext &ctx, Rec &rec, const char *field, double value);
  void emitVec(X3DExecutionContext &ctx, Rec &rec, const char *field,
               joint_math::V value);

  PhysicsBackend &backend_;
  std::vector<Rec> recs_;
  std::vector<Collection> collections_;
  std::map<std::pair<WorldHandle, BodyHandle>, Push> pushes_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_JOINT_DRIVER_HPP
