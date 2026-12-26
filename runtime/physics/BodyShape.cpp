// BodyShape.cpp — the collision and mass shape of a §37 RigidBody.
#include "BodyShape.hpp"

#include "FieldRead.hpp"
#include "Interpolation.hpp"
#include "MeshBuilder.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollidableOffset.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/CollisionCollection.hpp"
#include "x3d/nodes/CollisionSpace.hpp"
#include "x3d/nodes/Cone.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Sphere.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <map>
#include <string_view>
#include <tuple>
#include <utility>

namespace x3d::runtime {

namespace xn = x3d::nodes;

namespace {

/// A rigid placement: rotate, then translate.
struct Placement {
  Quat rotation{0, 0, 0, 1};
  SFVec3f translation{0, 0, 0};
};

SFVec3f rotate(const Quat &q, const SFVec3f &v) {
  const Quat r = quatMul(quatMul(q, Quat{v.x, v.y, v.z, 0}), Quat{-q.x, -q.y, -q.z, q.w});
  return SFVec3f{static_cast<float>(r.x), static_cast<float>(r.y), static_cast<float>(r.z)};
}

// parent ∘ (translation, rotation) of a collidable.
Placement compose(const Placement &parent, const SFVec3f &translation,
                  const SFRotation &rotation) {
  Placement out;
  const SFVec3f t = rotate(parent.rotation, translation);
  out.translation = SFVec3f{parent.translation.x + t.x, parent.translation.y + t.y,
                            parent.translation.z + t.z};
  out.rotation = quatMul(parent.rotation, quatFromRotation(rotation));
  return out;
}

// A centred sphere's collision shape is invariant under rotation. Keep it
// eligible for a sphere sweep, leaving the authored collidable pose intact.
bool canUseSingleShape(const Placement &p, ShapeDesc::Kind kind) {
  return p.translation.x == 0.0f && p.translation.y == 0.0f && p.translation.z == 0.0f &&
         (kind == ShapeDesc::Kind::Sphere || std::abs(p.rotation.w) >= 1.0 - 1e-12);
}

// The box bounding one CollidableShape's geometry in its own frame, and its
// centre (§37.4.6 CollisionSpace.useGeometry FALSE).
bool boundsShape(const X3DNode *geom, const geo::GeoProjection &projection,
                 const extract::MeshBuildOptions &options, ShapeDesc &out, SFVec3f &center) {
  center = SFVec3f{0, 0, 0};
  if (geom == nullptr) return false;
  if (auto *box = dynamic_cast<const xn::Box *>(geom)) {
    const SFVec3f s = box->getSize();
    out = ShapeDesc::box(SFVec3f{s.x * 0.5f, s.y * 0.5f, s.z * 0.5f});
    return true;
  }
  if (auto *sphere = dynamic_cast<const xn::Sphere *>(geom)) {
    const float r = sphere->getRadius();
    out = ShapeDesc::box(SFVec3f{r, r, r});
    return true;
  }
  if (auto *cyl = dynamic_cast<const xn::Cylinder *>(geom)) {
    const float r = cyl->getRadius();
    out = ShapeDesc::box(SFVec3f{r, cyl->getHeight() * 0.5f, r});
    return true;
  }
  const extract::MeshData mesh = extract::buildLocalMesh(geom, projection, options);
  if (mesh.topology != extract::Topology::Triangles || mesh.indices.empty()) return false;
  constexpr float inf = std::numeric_limits<float>::infinity();
  SFVec3f lo{inf, inf, inf}, hi{-inf, -inf, -inf};
  for (std::uint32_t i : mesh.indices) {
    if (i >= mesh.positions.size()) return false;
    const SFVec3f &p = mesh.positions[i];
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    lo = SFVec3f{std::min(lo.x, p.x), std::min(lo.y, p.y), std::min(lo.z, p.z)};
    hi = SFVec3f{std::max(hi.x, p.x), std::max(hi.y, p.y), std::max(hi.z, p.z)};
  }
  center = SFVec3f{(lo.x + hi.x) * 0.5f, (lo.y + hi.y) * 0.5f, (lo.z + hi.z) * 0.5f};
  out = ShapeDesc::box(SFVec3f{(hi.x - lo.x) * 0.5f, (hi.y - lo.y) * 0.5f, (hi.z - lo.z) * 0.5f});
  return true;
}

// The shape of one CollidableShape's geometry in its own frame. Box, Sphere
// and Cylinder stay exact; anything else is the renderer's tessellation.
bool partShape(const X3DNode *geom, const geo::GeoProjection &projection,
               const extract::MeshBuildOptions &options, std::size_t &triangleBudget,
               ShapeDesc &out) {
  if (geom == nullptr) return false;
  if (auto *box = dynamic_cast<const xn::Box *>(geom)) {
    const SFVec3f s = box->getSize();
    out = ShapeDesc::box(SFVec3f{s.x * 0.5f, s.y * 0.5f, s.z * 0.5f});
    return true;
  }
  if (auto *sphere = dynamic_cast<const xn::Sphere *>(geom)) {
    out = ShapeDesc::sphere(sphere->getRadius());
    return true;
  }
  if (auto *cyl = dynamic_cast<const xn::Cylinder *>(geom)) {
    out = ShapeDesc::cylinder(cyl->getRadius(), cyl->getHeight() * 0.5f);
    return true;
  }
  const extract::MeshData mesh = extract::buildLocalMesh(geom, projection, options);
  if (mesh.topology != extract::Topology::Triangles) return false;
  const std::size_t triangles = mesh.indices.size() / 3;
  if (triangles == 0 || triangles > triangleBudget) return false;
  triangleBudget -= triangles;
  // Weld the expanded corners so the mesh shares its edges.
  std::map<std::tuple<std::uint32_t, std::uint32_t, std::uint32_t>, std::uint32_t> index;
  std::vector<SFVec3f> points;
  std::vector<std::uint32_t> tris;
  tris.reserve(triangles * 3);
  auto bits = [](float f) {
    if (f == 0.0f) f = 0.0f; // -0 and +0 weld
    std::uint32_t u;
    std::memcpy(&u, &f, sizeof u);
    return u;
  };
  for (std::uint32_t i : mesh.indices) {
    if (i >= mesh.positions.size()) return false;
    const SFVec3f &p = mesh.positions[i];
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
    auto [it, fresh] = index.emplace(std::make_tuple(bits(p.x), bits(p.y), bits(p.z)),
                                     static_cast<std::uint32_t>(points.size()));
    if (fresh) points.push_back(p);
    tris.push_back(it->second);
  }
  out = ShapeDesc::mesh(std::move(points), std::move(tris));
  return true;
}

struct Walker {
  const geo::GeoProjection &projection;
  const extract::MeshBuildOptions &options;
  BodyShape &out;
  const ColliderFilter *filter = nullptr;
  const std::vector<PlacedCollidable> *placed = nullptr;
  std::size_t triangleBudget = kMaxCollisionTriangles;

  void walk(const SFNode &node, const Placement &parent, std::size_t depth) {
    auto *collidable = dynamic_cast<const xn::X3DNBodyCollidableNode *>(node.get());
    if (collidable == nullptr || !collidable->getEnabled()) return;
    if (depth > kMaxCollidableNesting) return;
    SFVec3f translation = collidable->getTranslation();
    SFRotation rotation = collidable->getRotation();
    if (depth == 0 && placed != nullptr)
      for (const PlacedCollidable &p : *placed)
        if (p.node.get() == collidable) {
          translation = p.translation;
          rotation = p.rotation;
          break;
        }
    Placement here = compose(parent, translation, rotation);
    if (auto *offset = dynamic_cast<const xn::CollidableOffset *>(node.get())) {
      walk(offset->getCollidable(), here, depth + 1);
      return;
    }
    auto *cs = dynamic_cast<const xn::CollidableShape *>(node.get());
    if (cs == nullptr) return;
    if (filter != nullptr && (filter->allOff || filter->off.contains(node.get()))) return;
    ++out.enabledCollidables;
    auto *shapeNode = dynamic_cast<const xn::Shape *>(cs->getShape().get());
    ShapePart part;
    SFVec3f center{0, 0, 0};
    const bool bounds = filter != nullptr && filter->boundsOnly.contains(node.get());
    const X3DNode *geom = shapeNode ? shapeNode->getGeometry().get() : nullptr;
    if (shapeNode == nullptr ||
        !(bounds ? boundsShape(geom, projection, options, part.shape, center)
                 : partShape(geom, projection, options, triangleBudget, part.shape))) {
      ++out.skippedParts;
      return;
    }
    if (center.x != 0.0f || center.y != 0.0f || center.z != 0.0f) {
      // The bounds box sits off the collidable's origin.
      const SFVec3f c = rotate(here.rotation, center);
      here.translation = SFVec3f{here.translation.x + c.x, here.translation.y + c.y,
                                 here.translation.z + c.z};
    }
    part.translation = here.translation;
    part.rotation = rotationFromQuat(here.rotation);
    parts.push_back(std::move(part));
    placements.push_back(here);
    nodes.push_back(node);
  }

  std::vector<ShapePart> parts;
  std::vector<Placement> placements;
  std::vector<SFNode> nodes;
};

} // namespace

bool buildBodyShape(const xn::RigidBody &body, const geo::GeoProjection &projection,
                    const extract::MeshBuildOptions &options, BodyShape &out,
                    const ColliderFilter *filter,
                    const std::vector<PlacedCollidable> *placed) {
  return buildBodyShape(body.getGeometry(), projection, options, out, filter, placed);
}

bool buildBodyShape(const MFNode &collidables, const geo::GeoProjection &projection,
                    const extract::MeshBuildOptions &options, BodyShape &out,
                    const ColliderFilter *filter,
                    const std::vector<PlacedCollidable> *placed) {
  out = BodyShape{};
  Walker w{projection, options, out, filter, placed, kMaxCollisionTriangles, {}, {}, {}};
  for (const SFNode &g : collidables) w.walk(g, Placement{}, 0);
  if (w.parts.empty()) return false;
  out.partNodes = std::move(w.nodes);
  if (w.parts.size() == 1 && canUseSingleShape(w.placements.front(), w.parts.front().shape.kind)) {
    out.shape = std::move(w.parts.front().shape);
  } else {
    out.shape.kind = ShapeDesc::Kind::Compound;
    out.shape.parts = std::move(w.parts);
  }
  return true;
}

namespace {

// Depth-first over collidables; `bounds` is the nearest enclosing space's
// choice (false outside any space), `off` whether any enclosing space is
// disabled.
void collectFilter(const SFNode &node, bool bounds, bool off, std::size_t depth,
                   ColliderFilter &out, std::unordered_set<const X3DNode *> &visited,
                   std::vector<const X3DNode *> *spaces) {
  if (!node || depth > kMaxCollidableNesting) return;
  if (auto *space = dynamic_cast<const xn::CollisionSpace *>(node.get())) {
    if (!visited.insert(space).second) return;
    if (spaces) spaces->push_back(space);
    for (const SFNode &c : space->getCollidables())
      collectFilter(c, !space->getUseGeometry(), off || !space->getEnabled(), depth + 1, out,
                    visited, spaces);
  } else if (auto *offset = dynamic_cast<const xn::CollidableOffset *>(node.get())) {
    if (!visited.insert(offset).second) return;
    collectFilter(offset->getCollidable(), bounds, off, depth + 1, out, visited, spaces);
  } else if (dynamic_cast<const xn::CollidableShape *>(node.get())) {
    if (bounds) out.boundsOnly.insert(node.get());
    if (off) out.off.insert(node.get());
  }
}

} // namespace

ColliderFilter colliderFilter(const xn::RigidBodyCollection &collection,
                              std::vector<const X3DNode *> *spaces) {
  return colliderFilter(
      dynamic_cast<const xn::CollisionCollection *>(collection.getCollider().get()), spaces);
}

ColliderFilter colliderFilter(const xn::CollisionCollection *cc,
                              std::vector<const X3DNode *> *spaces) {
  ColliderFilter out;
  std::unordered_set<const X3DNode *> visited;
  if (cc == nullptr) return out;
  out.allOff = !cc->getEnabled();
  for (const SFNode &c : cc->getCollidables())
    collectFilter(c, false, false, 0, out, visited, spaces);
  return out;
}

std::vector<SFNode> listedCollidables(const xn::CollisionCollection &collider) {
  std::vector<SFNode> out;
  std::unordered_set<const X3DNode *> seen;
  auto add = [&](const MFNode &nodes, std::size_t depth, auto &self) -> void {
    if (depth > kMaxCollidableNesting) return;
    for (const SFNode &n : nodes) {
      if (!n || !seen.insert(n.get()).second) continue;
      if (auto *space = dynamic_cast<const xn::CollisionSpace *>(n.get()))
        self(space->getCollidables(), depth + 1, self);
      else if (dynamic_cast<const xn::X3DNBodyCollidableNode *>(n.get()))
        out.push_back(n);
    }
  };
  add(collider.getCollidables(), 0, add);
  return out;
}

void addWithNested(const MFNode &collidables, std::unordered_set<const X3DNode *> &out) {
  for (const SFNode &c : collidables) {
    SFNode n = c;
    while (n && out.insert(n.get()).second) {
      auto *offset = dynamic_cast<const xn::CollidableOffset *>(n.get());
      n = offset ? offset->getCollidable() : nullptr;
    }
  }
}

std::vector<const X3DNode *> shapeSources(const xn::RigidBody &body) {
  return shapeSources(body.getGeometry());
}

std::vector<const X3DNode *> shapeSources(const MFNode &collidables) {
  std::vector<const X3DNode *> out;
  std::unordered_set<const X3DNode *> seen;
  auto add = [&](const X3DNode *n) {
    if (n != nullptr && seen.insert(n).second) out.push_back(n);
  };
  for (const SFNode &g : collidables) add(g.get());
  // `out` grows as it is walked, so nesting needs no recursion.
  for (std::size_t i = 0; i < out.size(); ++i) {
    if (auto *offset = dynamic_cast<const xn::CollidableOffset *>(out[i])) {
      add(offset->getCollidable().get());
    } else if (auto *cs = dynamic_cast<const xn::CollidableShape *>(out[i])) {
      add(cs->getShape().get());
    } else if (auto *shape = dynamic_cast<const xn::Shape *>(out[i])) {
      add(shape->getGeometry().get());
    } else {
      forEachChildNode(*out[i], [&](const x3d::core::FieldInfo &f, const SFNode &child) {
        const std::string_view name = f.x3dName;
        if (name != "metadata" && name != "color" && name != "normal" && name != "texCoord" &&
            name != "tangent" && name != "fogCoord" && name != "attrib")
          add(child.get());
      });
    }
  }
  return out;
}

ShapeDesc massShape(const xn::RigidBody &body) {
  const X3DNode *model = body.getMassDensityModel().get();
  if (auto *box = dynamic_cast<const xn::Box *>(model)) {
    const SFVec3f s = box->getSize();
    return ShapeDesc::box(SFVec3f{s.x * 0.5f, s.y * 0.5f, s.z * 0.5f});
  }
  if (auto *sphere = dynamic_cast<const xn::Sphere *>(model))
    return ShapeDesc::sphere(sphere->getRadius());
  if (auto *cyl = dynamic_cast<const xn::Cylinder *>(model))
    return ShapeDesc::cylinder(cyl->getRadius(), cyl->getHeight() * 0.5f);
  return ShapeDesc::sphere(1.0f);
}

bool massDensityInertia(const xn::RigidBody &body, float mass, SFMatrix3f &out) {
  const X3DNode *model = body.getMassDensityModel().get();
  float ixx = 0, iyy = 0, izz = 0;
  if (auto *box = dynamic_cast<const xn::Box *>(model)) {
    const SFVec3f s = box->getSize();
    ixx = mass * (s.y * s.y + s.z * s.z) / 12.0f;
    iyy = mass * (s.x * s.x + s.z * s.z) / 12.0f;
    izz = mass * (s.x * s.x + s.y * s.y) / 12.0f;
  } else if (auto *sphere = dynamic_cast<const xn::Sphere *>(model)) {
    const float r = sphere->getRadius();
    ixx = iyy = izz = 0.4f * mass * r * r;
  } else if (auto *cyl = dynamic_cast<const xn::Cylinder *>(model)) {
    const float r = cyl->getRadius(), h = cyl->getHeight();
    iyy = 0.5f * mass * r * r;
    ixx = izz = mass * (3.0f * r * r + h * h) / 12.0f;
  } else if (auto *cone = dynamic_cast<const xn::Cone *>(model)) {
    // About the cone's centre of mass, a quarter of the height above its base.
    const float r = cone->getBottomRadius(), h = cone->getHeight();
    iyy = 0.3f * mass * r * r;
    ixx = izz = mass * (0.15f * r * r + 0.0375f * h * h);
  } else {
    return false;
  }
  out = SFMatrix3f{};
  for (int r = 0; r < 3; ++r)
    for (int c = 0; c < 3; ++c) out.matrix[r][c] = 0.0f;
  out.matrix[0][0] = ixx;
  out.matrix[1][1] = iyy;
  out.matrix[2][2] = izz;
  return true;
}

} // namespace x3d::runtime
