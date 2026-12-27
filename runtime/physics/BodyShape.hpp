// The collision and mass shape of a §37 RigidBody, built from its geometry
// field for PhysicsBackend::addBody.
#ifndef X3D_RUNTIME_PHYSICS_BODY_SHAPE_HPP
#define X3D_RUNTIME_PHYSICS_BODY_SHAPE_HPP

#include "PhysicsBackend.hpp"

#include "CoreTypes.hpp"

#include <cstddef>
#include <memory>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::nodes {
class X3DNode;
class X3DNBodyCollidableNode;
class CollisionCollection;
class RigidBody;
class RigidBodyCollection;
}
namespace x3d::runtime::geo {
class GeoProjection;
}
namespace x3d::runtime::extract {
struct MeshBuildOptions;
}

namespace x3d::runtime {

/// Most triangles one body's collision shape takes; geometry past it is left
/// out of the shape and counted in BodyShape::skippedParts.
inline constexpr std::size_t kMaxCollisionTriangles = 262144;

/// Deepest CollidableOffset nesting followed.
inline constexpr std::size_t kMaxCollidableNesting = 64;

/// A RigidBody's collision shape and the CollidableShape behind each part.
struct BodyShape {
  /// One primitive or mesh for a single part at the identity offset or a
  /// centred sphere at any rotation. Otherwise a Compound.
  ShapeDesc shape;
  /// The CollidableShape of each part, in ShapeDesc::parts order (one entry
  /// for a single shape). A contact's part index selects Contact.geometry.
  std::vector<SFNode> partNodes;
  /// Enabled collidables in the geometry field (CollidableOffsets count the
  /// collidables they hold). Zero with a non-empty geometry field: the body
  /// moves but collides with nothing.
  std::size_t enabledCollidables = 0;
  /// Enabled CollidableShapes whose geometry produced no shape: no geometry,
  /// lines or points, or past kMaxCollisionTriangles.
  std::size_t skippedParts = 0;
};

/// A body's top-level collidable and its authored offset from the body's
/// centre. The step moves each such collidable to its world placement
/// (§37.3.1), so a shape built later takes the offset from here.
struct PlacedCollidable {
  std::shared_ptr<nodes::X3DNBodyCollidableNode> node;
  SFVec3f translation{0, 0, 0};
  SFRotation rotation{0, 0, 1, 0};
  /// The world placement the step last wrote to the node, once it has. A node
  /// that still holds it has no offset of its own to read.
  std::optional<std::pair<SFVec3f, SFRotation>> written;
};

/// How a RigidBodyCollection's collider CollisionCollection shapes the
/// collision detection of its bodies' collidables.
struct ColliderFilter {
  /// CollidableShapes whose nearest enclosing CollisionSpace has useGeometry
  /// FALSE: they collide as the box bounding their geometry (§37.4.6).
  std::unordered_set<const nodes::X3DNode *> boundsOnly;
  /// CollidableShapes inside a disabled CollisionSpace: they take no part in
  /// collision detection (§37.3.2).
  std::unordered_set<const nodes::X3DNode *> off;
  /// The collider is disabled, so its collision detection does not run and
  /// no collidable of the collection collides (§37.4.4).
  bool allOff = false;
};

/**
 * @brief Build the collision shape of `body` from its geometry field (§37.4.10).
 * @details Every enabled CollidableShape becomes a part, placed by the
 *          translation and rotation of it and of each enclosing
 *          CollidableOffset (§37.4.3, §37.4.4). Box, Sphere and Cylinder are
 *          exact primitives; any other geometry is tessellated as the
 *          renderer sees it (extract::buildLocalMesh) into a triangle mesh.
 *          With a `filter`, a CollidableShape in `boundsOnly` collides as the
 *          box bounding its geometry instead, and one in `off` (or every one,
 *          with `allOff`) counts as disabled. A top-level collidable listed in
 *          `placed` sits at the offset recorded there instead of its own
 *          translation and rotation.
 * @return false when no part was built.
 */
bool buildBodyShape(const nodes::RigidBody &body, const geo::GeoProjection &projection,
                    const extract::MeshBuildOptions &options, BodyShape &out,
                    const ColliderFilter *filter = nullptr,
                    const std::vector<PlacedCollidable> *placed = nullptr);

/// The same for a list of top-level collidables.
bool buildBodyShape(const MFNode &collidables, const geo::GeoProjection &projection,
                    const extract::MeshBuildOptions &options, BodyShape &out,
                    const ColliderFilter *filter = nullptr,
                    const std::vector<PlacedCollidable> *placed = nullptr);

/**
 * @brief The ColliderFilter of a RigidBodyCollection's collider (§37.3.2,
 *        §37.4.4, §37.4.6).
 * @details Walks the collider CollisionCollection's collidables through
 *          CollisionSpaces and CollidableOffsets. A CollidableShape whose
 *          nearest enclosing CollisionSpace has useGeometry FALSE is
 *          bounds-only; one with a disabled CollisionSpace anywhere above it
 *          is off. Shapes outside any space keep their geometry. `spaces`
 *          receives every CollisionSpace visited, so a change to one can be
 *          watched. No collider: an empty filter.
 */
ColliderFilter colliderFilter(const nodes::RigidBodyCollection &collection,
                              std::vector<const nodes::X3DNode *> *spaces = nullptr);

/// The same for one CollisionCollection; null gives an empty filter.
ColliderFilter colliderFilter(const nodes::CollisionCollection *collider,
                              std::vector<const nodes::X3DNode *> *spaces = nullptr);

/// The CollidableShapes and CollidableOffsets a CollisionCollection lists,
/// itself or through its CollisionSpaces, each once.
std::vector<SFNode> listedCollidables(const nodes::CollisionCollection &collider);

/// `collidables` and every collidable their CollidableOffsets hold.
void addWithNested(const MFNode &collidables, std::unordered_set<const nodes::X3DNode *> &out);

/**
 * @brief Every node the shape of `body` is built from: its collidables, their
 *        Shapes, and each geometry with the nodes below it that place its
 *        surface. Colours, normals and texture coordinates are left out.
 */
std::vector<const nodes::X3DNode *> shapeSources(const nodes::RigidBody &body);
std::vector<const nodes::X3DNode *> shapeSources(const MFNode &collidables);

/// §37.4.10 massDensityModel as a shape for a body that collides with nothing:
/// a Box, Sphere or Cylinder; anything else is a unit sphere.
ShapeDesc massShape(const nodes::RigidBody &body);

/**
 * @brief The inertia tensor of `mass` spread through the body's
 *        massDensityModel (a solid Box, Sphere, Cylinder or Cone about its centre of mass).
 * @return false when massDensityModel is none of those, leaving `out` alone.
 */
bool massDensityInertia(const nodes::RigidBody &body, float mass, SFMatrix3f &out);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_BODY_SHAPE_HPP
