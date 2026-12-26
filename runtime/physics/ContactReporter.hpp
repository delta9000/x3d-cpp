// §37.4.5: CollisionSensor reports resolved contacts without feeding them back
// into the solver. PhysicsSystem resolves backend handles to scene nodes.
#ifndef X3D_RUNTIME_PHYSICS_CONTACT_REPORTER_HPP
#define X3D_RUNTIME_PHYSICS_CONTACT_REPORTER_HPP

#include <cstdint>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::nodes {
class CollisionCollection;
class CollisionSensor;
}

namespace x3d::runtime {

class X3DExecutionContext;

/**
 * @brief One contact resolved to scene nodes, ready to report.
 * @details The PhysicsSystem fills this from a backend ContactPoint: handles ->
 *          the RigidBody + CollidableShape SFNodes, plus a stable pairKey built
 *          from enrollment ordinals (min<<32 | max) so dedupe + ordering are
 *          deterministic regardless of pointer addresses or engine callback order.
 */
struct ResolvedContact {
  SFNode body1;
  SFNode body2;
  SFNode geometry1;
  SFNode geometry2;
  SFVec3f position{0, 0, 0};
  SFVec3f normal{0, 1, 0};
  float depth = 0.0f;
  float impulse = 0.0f;       ///< ContactPoint::impulse
  float approachSpeed = 0.0f; ///< ContactPoint::approachSpeed
  std::uint64_t pairKey = 0;
  /// The touching parts of the lower- and higher-ordinal body (high << 32 |
  /// low), so two collidables of one body report separately.
  std::uint64_t partKey = 0;
};

/** §37 CollisionSensor outputs are deduplicated per collidable pair by maximum
 *  depth and sorted by pairKey, then partKey. isActive is emitted only on
 *  transitions. */
class ContactReporter {
public:
  /** @brief Enroll a CollisionSensor to watch (idempotent per pointer). */
  void addSensor(x3d::nodes::CollisionSensor *sensor);

  void removeSensor(x3d::nodes::CollisionSensor *sensor);

  bool hasSensors() const { return !sensors_.empty(); }
  const std::vector<x3d::nodes::CollisionSensor *> &sensors() const { return sensors_; }

  void report(const std::vector<ResolvedContact> &contacts,
              X3DExecutionContext &ctx);

private:
  void reportSensor(x3d::nodes::CollisionSensor *sensor,
                    const std::vector<ResolvedContact> &contacts,
                    X3DExecutionContext &ctx);

  /// Flatten collidables into a CollidableShape set, descending nested
  /// CollisionSpaces and CollidableOffsets (a contact names the
  /// CollidableShape it touched; visited-guard against shared/cyclic nodes).
  void collectCollidables(const MFNode &nodes,
                          std::unordered_set<const X3DNode *> &out);

  static void addUnique(MFNode &out, std::unordered_set<const X3DNode *> &seen,
                        const SFNode &n);

  /// Build one Contact: geometry from the engine, response from the collection.
  static SFNode makeContact(const ResolvedContact &c,
                            const x3d::nodes::CollisionCollection &col);

  /// Emit isActive only when it changes (per-sensor previous state).
  void setActive(x3d::nodes::CollisionSensor *sensor, bool active,
                 X3DExecutionContext &ctx);

  std::vector<x3d::nodes::CollisionSensor *> sensors_;
  std::unordered_map<x3d::nodes::CollisionSensor *, bool> active_;
  std::unordered_set<const X3DNode *> visitedSpaces_;  // scratch for flatten
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_CONTACT_REPORTER_HPP
