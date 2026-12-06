// BodyShape.cpp — the collision and mass shape of a §37 RigidBody.
#include "BodyShape.hpp"

#include "Interpolation.hpp"
#include "MeshBuilder.hpp"

#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/CollidableOffset.hpp"
#include "x3d/nodes/CollidableShape.hpp"
#include "x3d/nodes/Cylinder.hpp"
#include "x3d/nodes/RigidBody.hpp"
#include "x3d/nodes/Shape.hpp"
#include "x3d/nodes/Sphere.hpp"

#include <cmath>
#include <cstring>
#include <map>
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
Placement compose(const Placement &parent, const xn::X3DNBodyCollidableNode &c) {
  Placement out;
  const SFVec3f t = rotate(parent.rotation, c.getTranslation());
  out.translation = SFVec3f{parent.translation.x + t.x, parent.translation.y + t.y,
                            parent.translation.z + t.z};
  out.rotation = quatMul(parent.rotation, quatFromRotation(c.getRotation()));
  return out;
}

bool isIdentity(const Placement &p) {
  return p.translation.x == 0.0f && p.translation.y == 0.0f && p.translation.z == 0.0f &&
         std::abs(p.rotation.w) >= 1.0 - 1e-12;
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
  std::size_t triangleBudget = kMaxCollisionTriangles;

  void walk(const SFNode &node, const Placement &parent, std::size_t depth) {
    auto *collidable = dynamic_cast<const xn::X3DNBodyCollidableNode *>(node.get());
    if (collidable == nullptr || !collidable->getEnabled()) return;
    if (depth > kMaxCollidableNesting) return;
    const Placement here = compose(parent, *collidable);
    if (auto *offset = dynamic_cast<const xn::CollidableOffset *>(node.get())) {
      walk(offset->getCollidable(), here, depth + 1);
      return;
    }
    auto *cs = dynamic_cast<const xn::CollidableShape *>(node.get());
    if (cs == nullptr) return;
    ++out.enabledCollidables;
    auto *shapeNode = dynamic_cast<const xn::Shape *>(cs->getShape().get());
    ShapePart part;
    if (shapeNode == nullptr ||
        !partShape(shapeNode->getGeometry().get(), projection, options, triangleBudget,
                   part.shape)) {
      ++out.skippedParts;
      return;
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
                    const extract::MeshBuildOptions &options, BodyShape &out) {
  out = BodyShape{};
  Walker w{projection, options, out, kMaxCollisionTriangles, {}, {}, {}};
  for (const SFNode &g : body.getGeometry()) w.walk(g, Placement{}, 0);
  if (w.parts.empty()) return false;
  out.partNodes = std::move(w.nodes);
  if (w.parts.size() == 1 && isIdentity(w.placements.front())) {
    out.shape = std::move(w.parts.front().shape);
  } else {
    out.shape.kind = ShapeDesc::Kind::Compound;
    out.shape.parts = std::move(w.parts);
  }
  return true;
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
