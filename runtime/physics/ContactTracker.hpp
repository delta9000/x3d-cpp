// The contacts of the last tick as a host reads them: which pairs began to
// touch, still touch or parted, and how hard they met.
#ifndef X3D_RUNTIME_PHYSICS_CONTACT_TRACKER_HPP
#define X3D_RUNTIME_PHYSICS_CONTACT_TRACKER_HPP

#include "ContactReporter.hpp"
#include "CoreTypes.hpp"
#include "NodeIdentity.hpp"

#include <array>
#include <cstdint>
#include <map>
#include <utility>
#include <vector>

namespace x3d::runtime {

/// Two collidables in contact during a tick (PhysicsSystem::contacts).
struct BodyContact {
  enum class Phase {
    Began,    ///< They touched for the first time, or again after parting.
    Touching, ///< They touched in an earlier tick and have not parted.
    Ended     ///< They parted; the geometry is that of the last contact.
  };
  Phase phase = Phase::Began;
  /// The RigidBodies; null for a collidable that no body holds.
  SFNode body1;
  SFNode body2;
  /// The CollidableShapes that touched.
  SFNode geometry1;
  SFNode geometry2;
  /// Their identities when they began to touch, which name a node that has
  /// left the scene since: body1, body2, geometry1, geometry2.
  std::array<NodeId, 4> ids{};
  /// World space, where the tick's strongest contact was. The normal points
  /// from body1 to body2; depth is the penetration along it.
  SFVec3f position{0, 0, 0};
  SFVec3f normal{0, 1, 0};
  float depth = 0.0f;
  /// The impulse along the normal that kept them apart, summed over the tick's
  /// steps (N s). Friction is not part of it.
  float impulse = 0.0f;
  /// The highest speed at which the touching points closed along the normal,
  /// before a step stopped them (m/s).
  float approachSpeed = 0.0f;
};

/** Turns the contacts the engine reports step by step into one entry per pair
 *  of collidables and tick. The engine also reports pairs that are only close:
 *  a pair begins to touch when the solver first pushes it apart or finds it
 *  overlapping, and parts when the engine stops reporting it. */
class ContactTracker {
public:
  /// Take the contacts of a tick that stepped.
  void update(const std::vector<ResolvedContact> &contacts, X3DExecutionContext &ctx);
  /// A tick passed without a step: what touches still does, and nothing met.
  void idle();
  /// The pairs that touch, in enrollment order, then those that parted.
  const std::vector<BodyContact> &contacts() const { return contacts_; }

private:
  /// ResolvedContact::pairKey and partKey.
  using Key = std::pair<std::uint64_t, std::uint64_t>;
  std::map<Key, BodyContact> touching_;
  std::vector<BodyContact> contacts_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_CONTACT_TRACKER_HPP
