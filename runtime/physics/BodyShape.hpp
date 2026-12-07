// The collision and mass shape of a §37 RigidBody, built from its geometry
// field for PhysicsBackend::addBody.
#ifndef X3D_RUNTIME_PHYSICS_BODY_SHAPE_HPP
#define X3D_RUNTIME_PHYSICS_BODY_SHAPE_HPP

#include "PhysicsBackend.hpp"

#include "x3d/core/X3Dtypes.hpp"

#include <cstddef>
#include <unordered_set>
#include <vector>

namespace x3d::nodes {
class X3DNode;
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
  /// One primitive or mesh when the body has one part at the identity
  /// offset; a Compound otherwise.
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

/**
 * @brief Build the collision shape of `body` from its geometry field (§37.4.10).
 * @details Every enabled CollidableShape becomes a part, placed by the
 *          translation and rotation of it and of each enclosing
 *          CollidableOffset (§37.4.3, §37.4.4). Box, Sphere and Cylinder are
 *          exact primitives; any other geometry is tessellated as the
 *          renderer sees it (extract::buildLocalMesh) into a triangle mesh.
 *          A CollidableShape in `boundsOnly` collides as the box bounding its
 *          geometry instead (§37.4.6 CollisionSpace.useGeometry FALSE).
 * @return false when no part was built.
 */
bool buildBodyShape(const nodes::RigidBody &body, const geo::GeoProjection &projection,
                    const extract::MeshBuildOptions &options, BodyShape &out,
                    const std::unordered_set<const nodes::X3DNode *> *boundsOnly = nullptr);

/**
 * @brief The CollidableShapes of a RigidBodyCollection's collider that
 *        collide by their bounds (§37.4.6).
 * @details Walks the collider CollisionCollection's collidables through
 *          CollisionSpaces and CollidableOffsets; a CollidableShape whose
 *          nearest enclosing CollisionSpace has useGeometry FALSE is listed.
 *          Shapes outside any space keep their geometry. `spaces` receives
 *          every CollisionSpace visited, so a useGeometry change can be watched.
 */
std::unordered_set<const nodes::X3DNode *>
boundsOnlyCollidables(const nodes::RigidBodyCollection &collection,
                      std::vector<const nodes::X3DNode *> *spaces = nullptr);

/// §37.4.10 massDensityModel as a shape: a Box, Sphere or Cylinder; anything
/// else is a unit sphere.
ShapeDesc massShape(const nodes::RigidBody &body);

/**
 * @brief The inertia tensor of `mass` spread through the body's
 *        massDensityModel (a solid Box, Sphere or Cylinder about its centre).
 * @return false when massDensityModel is none of those, leaving `out` alone.
 */
bool massDensityInertia(const nodes::RigidBody &body, float mass, SFMatrix3f &out);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PHYSICS_BODY_SHAPE_HPP
