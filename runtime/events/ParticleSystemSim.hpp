// §40 ParticleSystems: emission, physics and ageing for every ParticleSystem,
// with the live particles published as extract::ParticleFrame. The step runs
// after each tick's event cascade (§40.2.5: changes apply first, then particles
// are generated, physics applied, and the result rendered).
//
// Where clause 40 leaves a rule open, the simulation does this:
//   - Particles live in the ParticleSystem's local frame and move with it.
//   - Emitters other than ExplosionEmitter emit maxParticles / particleLifetime
//     particles per second, never more than maxParticles alive.
//   - variation scales speed, mass and surfaceArea by 1 + variation * U(-1,1);
//     lifetimeVariation scales particleLifetime the same way.
//   - ForcePhysicsModel accelerates by force / mass; WindPhysicsModel pushes
//     with pressure 0.64615 * speed^2 (10^(2 log10 speed) x 0.64615) times
//     surfaceArea, the speed varied once per step by gustiness and the
//     direction per particle by turbulence; massless particles feel neither.
//   - colorKey and texCoordKey are particle ages in seconds.
//   - maxParticles above kMaxParticlesPerSystem (2^20) acts as that cap, so an
//     authored 2000000000 cannot allocate tens of GB in one tick.
#ifndef X3D_RUNTIME_PARTICLE_SYSTEM_SIM_HPP
#define X3D_RUNTIME_PARTICLE_SYSTEM_SIM_HPP

#include "OrderedNodeMap.hpp"
#include "Aabb.hpp"
#include "Interpolation.hpp"
#include "MeshBuilder.hpp"
#include "NodeKind.hpp"
#include "Particles.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSystem.hpp"

#include "x3d/nodes/BoundedPhysicsModel.hpp"
#include "x3d/nodes/Box.hpp"
#include "x3d/nodes/Color.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/ConeEmitter.hpp"
#include "x3d/nodes/ExplosionEmitter.hpp"
#include "x3d/nodes/ForcePhysicsModel.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/IndexedLineSet.hpp"
#include "x3d/nodes/ParticleSystem.hpp"
#include "x3d/nodes/PointEmitter.hpp"
#include "x3d/nodes/PolylineEmitter.hpp"
#include "x3d/nodes/SurfaceEmitter.hpp"
#include "x3d/nodes/TextureCoordinate.hpp"
#include "x3d/nodes/VolumeEmitter.hpp"
#include "x3d/nodes/WindPhysicsModel.hpp"

#include <algorithm>
#include <any>
#include <cmath>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <unordered_map>
#include <vector>

namespace x3d::runtime {

/// The most live particles one ParticleSystem holds, whatever its maxParticles.
inline constexpr std::int32_t kMaxParticlesPerSystem = 1 << 20;

class ParticleSystemSim : public System {
public:
  /** @param seed Seeds each system's generator, so a run is reproducible. */
  explicit ParticleSystemSim(std::uint32_t seed = 0x5eedu) : seed_(seed) {}
  ~ParticleSystemSim() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (!hasNodeKind(node, kKindParticleSystem)) return;
    if (auto *ps = dynamic_cast<x3d::nodes::ParticleSystem *>(node); ps && !states_.contains(ps)) {
      State state;
      state.rng.seed(seed_ + order_++);
      states_.try_emplace(ps, std::move(state));
      if (!meshListener_) {
        meshListener_ = ctx.addFieldWriteListener(
            [invalidate = ctx.guardCallback(*this, [this] { invalidateMeshes(); })](
                const FieldAddress &a) mutable {
              if (hasNodeKind(a.node, kKindGeometry | kKindGeometricProperty)) invalidate();
            });
      }
    }
  }

  void detach(X3DNode *node, X3DExecutionContext &ctx) override {
    if (states_.erase(dynamic_cast<x3d::nodes::ParticleSystem *>(node)) && states_.empty()) {
      ctx.removeListener(meshListener_);
      meshListener_ = 0;
      // Geometry may change while no particle system is attached.
      invalidateMeshes();
    }
  }

  /**
   * @brief Advance every system to ctx.now(): restart or clear on `enabled`,
   *        emit, apply physics, age, rebuild frames, and post isActive.
   * @details installParticleSystems() runs it after each tick's cascade.
   */
  void step(X3DExecutionContext &ctx) {
    const double now = ctx.now();
    for (auto &[node, state] : states_) {
      const bool had = !state.frame.empty();
      advance(*node, state, now, ctx);
      if (had || !state.frame.empty()) ctx.markBoundsChanged(node);
    }
  }

  /**
   * @brief The local extent of `system`'s live particles as drawn: each
   *        particle's point, line, quad or sprite, or the geometry template
   *        placed at it. Empty without particles.
   */
  Aabb bounds(const X3DNode *system) const {
    Aabb box;
    const auto it = states_.find(mutableSystem(system));
    if (it == states_.end()) return box;
    const extract::ParticleFrame &f = it->second.frame;
    using G = extract::ParticleGeometry;
    Aabb shape; // one particle's extent around its position
    const extract::MeshData *geometry = f.type == G::Geometry ? particleGeometry(system) : nullptr;
    if (geometry)
      for (const SFVec3f &p : geometry->positions) shape.expand(p);
    for (std::size_t i = 0; i < f.size(); ++i) {
      const SFVec3f &c = f.positions[i];
      const SFVec2f &size = f.sizes[i];
      SFVec3f half{0, 0, 0};
      switch (f.type) {
      case G::Point: break;
      case G::Line: half = vec3::scale({1, 1, 1}, 0.5f * size.y); break;
      case G::Quad:
      case G::Triangle: half = {0.5f * size.x, 0.5f * size.y, 0.0f}; break;
      case G::Sprite: half = vec3::scale({1, 1, 1}, 0.5f * std::hypot(size.x, size.y)); break;
      case G::Geometry:
        if (!shape.empty) {
          box.expand(vec3::add(shape.min, c));
          box.expand(vec3::add(shape.max, c));
        }
        continue;
      }
      box.expand(vec3::sub(c, half));
      box.expand(vec3::add(c, half));
    }
    return box;
  }

  /** @brief The live particles of `system`, or null when it is not attached. */
  const extract::ParticleFrame *frame(const X3DNode *system) const {
    const auto it = states_.find(mutableSystem(system));
    return it == states_.end() ? nullptr : &it->second.frame;
  }

  /**
   * @brief The pickable particle surface of `system` (§40.4.5: QUAD, TRIANGLE
   *        and GEOMETRY particles pick; POINT, SPRITE and LINE do not), in its
   *        local frame. Null when nothing is pickable.
   */
  std::shared_ptr<const extract::MeshData> pickMesh(const X3DNode *system) const {
    const auto *ps = dynamic_cast<const x3d::nodes::ParticleSystem *>(system);
    const auto it = states_.find(mutableSystem(system));
    if (it == states_.end() || !ps) return nullptr;
    const State &s = it->second;
    using G = extract::ParticleGeometry;
    if (s.frame.empty() || s.frame.type == G::Point || s.frame.type == G::Sprite ||
        s.frame.type == G::Line)
      return nullptr;
    if (!s.pickMesh) {
      const extract::MeshData *geometry = nullptr;
      if (s.frame.type == G::Geometry)
        if (const auto *mesh = cachedMesh(ps->getGeometry())) geometry = &mesh->mesh;
      s.pickMesh = std::make_shared<const extract::MeshData>(
          extract::particleMesh(s.frame, {}, geometry));
    }
    return s.pickMesh->indices.empty() ? nullptr : s.pickMesh;
  }

  /** @brief The local mesh of a GEOMETRY system's `geometry`, or null. */
  const extract::MeshData *particleGeometry(const X3DNode *system) const {
    const auto *ps = dynamic_cast<const x3d::nodes::ParticleSystem *>(system);
    const auto *mesh = ps ? cachedMesh(ps->getGeometry()) : nullptr;
    return mesh ? &mesh->mesh : nullptr;
  }

  std::size_t systemCount() const { return states_.size(); }

  /** @brief Drop cached geometry meshes (a geometry node was written). */
  void invalidateMeshes() {
    meshes_.clear();
    emitterMeshes_.clear();
    for (auto &[node, state] : states_) state.pickMesh.reset();
  }

private:
  // The map key for a lookup by const pointer.
  static x3d::nodes::ParticleSystem *mutableSystem(const X3DNode *n) {
    return const_cast<x3d::nodes::ParticleSystem *>(dynamic_cast<const x3d::nodes::ParticleSystem *>(n));
  }

  struct Particle {
    SFVec3f position{0, 0, 0};
    SFVec3f velocity{0, 0, 0};
    float age = 0.0f;
    float birthDelay = 0.0f; // time from the start of this step to birth
    float lifetime = 0.0f;
    float mass = 0.0f;
    float surfaceArea = 0.0f;
    SFVec2f size{0.02f, 0.02f};
  };

  struct State {
    std::mt19937 rng;
    std::vector<Particle> particles;
    double last = std::numeric_limits<double>::quiet_NaN();
    double carry = 0.0;
    bool exploded = false;
    extract::ParticleFrame frame;
    mutable std::shared_ptr<const extract::MeshData> pickMesh;
  };

  // Uniform in [lo, hi).
  static float uniform(std::mt19937 &rng, float lo, float hi) {
    return std::uniform_real_distribution<float>(lo, hi)(rng);
  }
  static float varied(std::mt19937 &rng, float value, float variation) {
    return value * (1.0f + variation * uniform(rng, -1.0f, 1.0f));
  }
  static SFVec3f randomUnit(std::mt19937 &rng) {
    const float z = uniform(rng, -1.0f, 1.0f);
    const float phi = uniform(rng, 0.0f, 6.28318530718f);
    const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return {r * std::cos(phi), r * std::sin(phi), z};
  }
  static SFVec3f directionOr(std::mt19937 &rng, const SFVec3f &d) {
    const SFVec3f n = vec3::normalizeOrZero(d);
    return vec3::dot(n, n) > 0.0f ? n : randomUnit(rng);
  }
  // Uniform over the solid angle of a cone of half-angle `angle` about `axis`.
  static SFVec3f inCone(std::mt19937 &rng, SFVec3f axis, float angle) {
    axis = vec3::normalizeOrZero(axis);
    if (vec3::dot(axis, axis) == 0.0f) axis = {0, 1, 0};
    const float cosMax = std::cos(std::clamp(angle, 0.0f, 3.14159265359f));
    const float cosT = 1.0f - uniform(rng, 0.0f, 1.0f) * (1.0f - cosMax);
    const float sinT = std::sqrt(std::max(0.0f, 1.0f - cosT * cosT));
    const float phi = uniform(rng, 0.0f, 6.28318530718f);
    const SFVec3f helper = std::fabs(axis.y) < 0.9f ? SFVec3f{0, 1, 0} : SFVec3f{1, 0, 0};
    const SFVec3f u = vec3::normalize(vec3::cross(helper, axis));
    const SFVec3f v = vec3::cross(axis, u);
    return vec3::add(vec3::scale(axis, cosT),
                     vec3::add(vec3::scale(u, sinT * std::cos(phi)), vec3::scale(v, sinT * std::sin(phi))));
  }

  struct CollisionTriangle {
    SFVec3f origin;
    SFVec3f edge1;
    SFVec3f edge2;
  };

  struct Boundary {
    const std::vector<CollisionTriangle> &triangles;
    SFVec3f interior{0, 0, 0};

    bool inside(const SFVec3f &p) const {
      return std::fabs(p.x) < interior.x && std::fabs(p.y) < interior.y &&
             std::fabs(p.z) < interior.z;
    }
  };

  struct ParticleMesh {
    extract::MeshData mesh;
    std::optional<std::vector<CollisionTriangle>> triangles;

    Boundary boundary(const X3DNode *geometry = nullptr) {
      if (!triangles) {
        std::vector<CollisionTriangle> built;
        built.reserve(mesh.indices.size() / 3);
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
          const SFVec3f &a = mesh.positions[mesh.indices[i]];
          const SFVec3f &b = mesh.positions[mesh.indices[i + 1]];
          const SFVec3f &c = mesh.positions[mesh.indices[i + 2]];
          built.push_back({a, vec3::sub(b, a), vec3::sub(c, a)});
        }
        triangles.emplace(std::move(built));
      }
      Boundary result{*triangles};
      if (dynamic_cast<const x3d::nodes::Box *>(geometry)) {
        // Every corner of the cached Box gives its half extents. Leave a
        // margin for rounding in the plane test and fall back for scales
        // where the triple products in segmentHit could overflow.
        const auto &c = mesh.positions.front();
        const SFVec3f half{std::fabs(c.x), std::fabs(c.y), std::fabs(c.z)};
        if (half.x < 1e12f && half.y < 1e12f && half.z < 1e12f)
          result.interior = vec3::scale(half, 1.0f - 16 * std::numeric_limits<float>::epsilon());
      }
      return result;
    }
  };

  // Keyed by address and checked against the owner, so a node built at a
  // freed node's address never reads the old node's mesh.
  ParticleMesh *cachedMesh(const SFNode &geometry) const {
    if (!geometry || !projection_) return nullptr;
    const X3DNode *key = geometry.get();
    auto it = meshes_.find(key);
    if (it != meshes_.end() && it->second.owner.lock().get() != key) {
      meshes_.erase(it);
      it = meshes_.end();
    }
    if (it == meshes_.end())
      it = meshes_.emplace(key, CachedMesh{geometry,
                                          {extract::buildLocalMesh(key, *projection_), {}}}).first;
    return it->second.data.mesh.indices.empty() ? nullptr : &it->second.data;
  }

  // A synthetic IndexedLineSet / IndexedFaceSet over an emitter's coord, so the
  // mesh builder reads every coordinate node type. Without a usable coordIndex
  // the points are taken in order.
  template <class Emitter>
  ParticleMesh *emitterMesh(const Emitter &e, bool faces) const {
    if (!e.getCoord() || !projection_) return nullptr;
    auto it = emitterMeshes_.find(&e);
    if (it != emitterMeshes_.end() && it->second.coord == e.getCoord() &&
        it->second.coordIndex == e.getCoordIndex())
      return it->second.data.mesh.indices.empty() ? nullptr : &it->second.data;
    EmitterMesh built{e.getCoord(), e.getCoordIndex(), {}};
    const auto buildWith = [&](const MFInt32 &index) {
      if (faces) {
        auto set = std::make_shared<x3d::nodes::IndexedFaceSet>();
        set->setCoord(e.getCoord());
        set->setCoordIndexUnchecked(index);
        set->setSolidUnchecked(false);
        return extract::buildLocalMesh(set.get(), *projection_);
      }
      auto set = std::make_shared<x3d::nodes::IndexedLineSet>();
      set->setCoord(e.getCoord());
      set->setCoordIndexUnchecked(index);
      return extract::buildLocalMesh(set.get(), *projection_);
    };
    built.data.mesh = buildWith(e.getCoordIndex());
    if (built.data.mesh.indices.empty()) {
      MFInt32 sequential;
      for (int i = 0; i < 4096; ++i) sequential.push_back(i);
      built.data.mesh = buildWith(sequential);
    }
    it = emitterMeshes_.insert_or_assign(&e, std::move(built)).first;
    return it->second.data.mesh.indices.empty() ? nullptr : &it->second.data;
  }

  struct Sample {
    SFVec3f position{0, 0, 0};
    SFVec3f direction{0, 1, 0};
  };

  // An area-weighted point on a triangle mesh, with its interpolated normal.
  static std::optional<Sample> onSurface(std::mt19937 &rng, const extract::MeshData &m) {
    if (m.topology != extract::Topology::Triangles) return std::nullopt;
    std::vector<double> areas;
    double total = 0.0;
    for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
      const auto &a = m.positions[m.indices[i]], &b = m.positions[m.indices[i + 1]],
                 &c = m.positions[m.indices[i + 2]];
      total += 0.5 * vec3::length(vec3::cross(vec3::sub(b, a), vec3::sub(c, a)));
      areas.push_back(total);
    }
    if (!(total > 0.0)) return std::nullopt;
    const double pick = uniform(rng, 0.0f, 1.0f) * total;
    const auto tri = static_cast<std::size_t>(
        std::min<std::ptrdiff_t>(std::lower_bound(areas.begin(), areas.end(), pick) - areas.begin(),
                                 static_cast<std::ptrdiff_t>(areas.size()) - 1));
    float u = uniform(rng, 0.0f, 1.0f), v = uniform(rng, 0.0f, 1.0f);
    if (u + v > 1.0f) { u = 1.0f - u; v = 1.0f - v; }
    const float w = 1.0f - u - v;
    const auto ia = m.indices[3 * tri], ib = m.indices[3 * tri + 1], ic = m.indices[3 * tri + 2];
    const auto &a = m.positions[ia], &b = m.positions[ib], &c = m.positions[ic];
    Sample s;
    s.position = vec3::add(vec3::scale(a, w), vec3::add(vec3::scale(b, u), vec3::scale(c, v)));
    SFVec3f n = vec3::cross(vec3::sub(b, a), vec3::sub(c, a));
    if (!m.ccw) n = vec3::scale(n, -1.0f);
    if (m.normals.size() == m.positions.size())
      n = vec3::add(vec3::scale(m.normals[ia], w),
                    vec3::add(vec3::scale(m.normals[ib], u), vec3::scale(m.normals[ic], v)));
    s.direction = vec3::normalize(n);
    return s;
  }

  // A length-weighted point on a line mesh.
  static std::optional<SFVec3f> onPolyline(std::mt19937 &rng, const extract::MeshData &m) {
    std::vector<double> lengths;
    double total = 0.0;
    for (std::size_t i = 0; i + 1 < m.indices.size(); i += 2) {
      total += vec3::length(vec3::sub(m.positions[m.indices[i + 1]], m.positions[m.indices[i]]));
      lengths.push_back(total);
    }
    if (lengths.empty()) return std::nullopt;
    if (!(total > 0.0)) return m.positions[m.indices[0]];
    const double pick = uniform(rng, 0.0f, 1.0f) * total;
    const auto seg = static_cast<std::size_t>(std::min<std::ptrdiff_t>(
        std::lower_bound(lengths.begin(), lengths.end(), pick) - lengths.begin(),
        static_cast<std::ptrdiff_t>(lengths.size()) - 1));
    const SFVec3f &a = m.positions[m.indices[2 * seg]], &b = m.positions[m.indices[2 * seg + 1]];
    return vec3::add(a, vec3::scale(vec3::sub(b, a), uniform(rng, 0.0f, 1.0f)));
  }

  Sample sampleEmitter(const x3d::nodes::X3DParticleEmitterNode &e, std::mt19937 &rng) const {
    Sample s;
    if (auto *p = dynamic_cast<const x3d::nodes::PointEmitter *>(&e)) {
      s.position = p->getPosition();
      s.direction = directionOr(rng, p->getDirection());
    } else if (auto *c = dynamic_cast<const x3d::nodes::ConeEmitter *>(&e)) {
      s.position = c->getPosition();
      s.direction = inCone(rng, c->getDirection(), c->getAngle());
    } else if (auto *x = dynamic_cast<const x3d::nodes::ExplosionEmitter *>(&e)) {
      s.position = x->getPosition();
      s.direction = randomUnit(rng);
    } else if (auto *l = dynamic_cast<const x3d::nodes::PolylineEmitter *>(&e)) {
      // No coordinates: a point source at the local origin.
      if (const auto *mesh = emitterMesh(*l, false))
        if (auto at = onPolyline(rng, mesh->mesh)) s.position = *at;
      s.direction = directionOr(rng, l->getDirection());
    } else if (auto *sf = dynamic_cast<const x3d::nodes::SurfaceEmitter *>(&e)) {
      // The surface normal; a non-solid surface emits from a random side.
      if (const auto *mesh = cachedMesh(sf->getSurface())) {
        if (auto at = onSurface(rng, mesh->mesh)) {
          s = *at;
          if (!mesh->mesh.solid && uniform(rng, 0.0f, 1.0f) < 0.5f) s.direction = vec3::scale(s.direction, -1.0f);
        }
      } else {
        s.direction = randomUnit(rng);
      }
    } else if (auto *v = dynamic_cast<const x3d::nodes::VolumeEmitter *>(&e)) {
      // A point on the volume's surface, heading to the internal or external side.
      s.direction = directionOr(rng, v->getDirection());
      if (const auto *mesh = emitterMesh(*v, true)) {
        if (auto at = onSurface(rng, mesh->mesh)) {
          s.position = at->position;
          const float side = vec3::dot(s.direction, at->direction);
          if ((v->getInternal() && side > 0.0f) || (!v->getInternal() && side < 0.0f))
            s.direction = vec3::sub(s.direction, vec3::scale(at->direction, 2.0f * side));
        }
      }
    }
    return s;
  }

  void spawn(const x3d::nodes::ParticleSystem &ps, const x3d::nodes::X3DParticleEmitterNode &e,
             State &s, float birthDelay) const {
    Particle p;
    const Sample at = sampleEmitter(e, s.rng);
    const float variation = e.getVariation();
    const float speed = varied(s.rng, e.getSpeed(), variation);
    p.velocity = vec3::scale(at.direction, speed);
    p.mass = std::max(0.0f, varied(s.rng, e.getMass(), variation));
    p.surfaceArea = std::max(0.0f, varied(s.rng, e.getSurfaceArea(), variation));
    p.lifetime = std::max(0.0f, varied(s.rng, ps.getParticleLifetime(), ps.getLifetimeVariation()));
    p.size = ps.getParticleSize();
    p.birthDelay = birthDelay;
    p.position = at.position;
    s.particles.push_back(p);
  }

  struct Wind {
    SFVec3f direction{1, 0, 0};
    float speed = 0.0f;
    float pressure = 0.0f;
    float turbulence = 0.0f;
  };

  // Segment p0 -> p1 against a triangle mesh: the nearest hit beyond the start.
  struct Hit { float t; SFVec3f normal; };
  static std::optional<Hit> segmentHit(const std::vector<CollisionTriangle> &triangles,
                                       const SFVec3f &p0, const SFVec3f &p1) {
    const SFVec3f d = vec3::sub(p1, p0);
    std::optional<Hit> best;
    for (const auto &[a, e1, e2] : triangles) {
      const SFVec3f pv = vec3::cross(d, e2);
      const float det = vec3::dot(e1, pv);
      if (std::fabs(det) < 1e-12f) continue;
      const SFVec3f tv = vec3::sub(p0, a);
      const SFVec3f qv = vec3::cross(tv, e1);
      const float distance = vec3::dot(e2, qv);
      // A plane more than twice a segment length away cannot hit. Keep the
      // original division and interval test for distances near either end.
      if (std::fabs(distance) > 2.0f * std::fabs(det)) continue;
      const float inv = 1.0f / det;
      const float t = distance * inv;
      if (t <= 1e-5f || t > 1.0f) continue;
      const float u = vec3::dot(tv, pv) * inv;
      if (u < 0.0f || u > 1.0f) continue;
      const float v = vec3::dot(d, qv) * inv;
      if (v < 0.0f || u + v > 1.0f) continue;
      if (!best || t < best->t) best = Hit{t, vec3::normalize(vec3::cross(e1, e2))};
    }
    return best;
  }

  // Reflect a particle's step off a surface: the same angle to the normal,
  // the remaining travel continuing from the impact (§40.4.1).
  static void bounce(const Boundary &boundary, Particle &p, SFVec3f start) {
    if (boundary.inside(start) && boundary.inside(p.position)) return;
    for (int k = 0; k < 4; ++k) {
      const auto hit = segmentHit(boundary.triangles, start, p.position);
      if (!hit) return;
      const SFVec3f travel = vec3::sub(p.position, start);
      const SFVec3f impact = vec3::add(start, vec3::scale(travel, hit->t));
      const SFVec3f &n = hit->normal;
      const auto reflect = [&n](const SFVec3f &v) {
        return vec3::sub(v, vec3::scale(n, 2.0f * vec3::dot(v, n)));
      };
      p.velocity = reflect(p.velocity);
      p.position = vec3::add(impact, reflect(vec3::scale(travel, 1.0f - hit->t)));
      start = vec3::add(impact, vec3::scale(vec3::normalizeOrZero(vec3::sub(p.position, impact)), 1e-5f));
    }
  }

  void integrate(const x3d::nodes::ParticleSystem &ps, State &s, float h,
                 const std::vector<Wind> &winds,
                 const std::vector<Boundary> &bounds) const {
    SFVec3f force{0, 0, 0};
    for (const auto &model : ps.getPhysics())
      if (auto *f = dynamic_cast<const x3d::nodes::ForcePhysicsModel *>(model.get()); f && f->getEnabled())
        force = vec3::add(force, f->getForce());
    for (Particle &p : s.particles) {
      const float elapsed = h - std::min(h, p.birthDelay);
      p.birthDelay = std::max(0.0f, p.birthDelay - h);
      if (elapsed <= 0.0f) continue;
      if (p.mass > 0.0f) {
        p.velocity = vec3::add(p.velocity, vec3::scale(force, elapsed / p.mass));
        for (const Wind &wind : winds) {
          if (wind.pressure <= 0.0f || p.surfaceArea <= 0.0f) continue;
          const SFVec3f dir = vec3::normalizeOrZero(
              vec3::add(wind.direction, vec3::scale(randomUnit(s.rng), wind.turbulence)));
          const float along = vec3::dot(p.velocity, wind.direction);
          if (along < wind.speed) {
            // The wind cannot push a particle past its own speed in one step;
            // the bound also keeps an enormous pressure finite.
            const float dv = std::min(wind.pressure * p.surfaceArea * elapsed / p.mass, 2.0f * wind.speed);
            p.velocity = vec3::add(p.velocity, vec3::scale(dir, dv));
            const float over = vec3::dot(p.velocity, wind.direction) - wind.speed;
            if (over > 0.0f) p.velocity = vec3::sub(p.velocity, vec3::scale(wind.direction, over));
          }
        }
      }
      const SFVec3f start = p.position;
      p.position = vec3::add(p.position, vec3::scale(p.velocity, elapsed));
      for (const auto &b : bounds) bounce(b, p, start);
      p.age += elapsed;
    }
  }

  void advance(x3d::nodes::ParticleSystem &ps, State &s, double now, X3DExecutionContext &ctx) {
    projection_ = &ctx.geoProjection();
    auto *emitter = dynamic_cast<const x3d::nodes::X3DParticleEmitterNode *>(ps.getEmitter().get());
    const bool enabled = ps.getEnabled();
    const auto setActive = [&](bool active) {
      if (ps.getIsActive() != active) ctx.postOutputEvent(&ps, "isActive", std::any(SFBool{active}));
    };
    // enabled FALSE removes every particle; TRUE restarts from local time zero.
    if (!enabled) {
      s.particles.clear();
      s.last = std::numeric_limits<double>::quiet_NaN();
      s.carry = 0.0;
      s.exploded = false;
      setActive(false);
      rebuildFrame(ps, s);
      return;
    }
    const double dt = std::isnan(s.last) ? 0.0 : std::max(0.0, now - s.last);
    s.last = now;

    const bool explosion = dynamic_cast<const x3d::nodes::ExplosionEmitter *>(emitter) != nullptr;
    const bool hadExploded = s.exploded;

    // Generation.
    const auto maxParticles =
        static_cast<std::size_t>(std::clamp(ps.getMaxParticles(), 0, kMaxParticlesPerSystem));
    if (emitter && ps.getCreateParticles() && emitter->getOn()) {
      if (explosion) {
        if (!s.exploded) {
          while (s.particles.size() < maxParticles) spawn(ps, *emitter, s, 0.0f);
          s.exploded = true;
        }
      } else if (ps.getParticleLifetime() > 0.0f && dt > 0.0) {
        s.carry += dt * double(maxParticles) / double(ps.getParticleLifetime());
        auto count = static_cast<std::size_t>(s.carry);
        s.carry -= double(count);
        count = std::min(count, maxParticles - std::min(maxParticles, s.particles.size()));
        // Births are spread over the step. Each new particle starts at the
        // emitter and only integrates the part of the step after its birth.
        for (std::size_t k = 0; k < count; ++k)
          spawn(ps, *emitter, s, static_cast<float>(dt * double(k + 1) / double(count + 1)));
      }
    }

    // Physics, in sub-steps of at most 1/60 s.
    std::vector<Wind> winds;
    std::vector<Boundary> bounds;
    for (const auto &model : ps.getPhysics()) {
      if (auto *w = dynamic_cast<const x3d::nodes::WindPhysicsModel *>(model.get()); w && w->getEnabled()) {
        Wind gust;
        gust.direction = vec3::normalizeOrZero(w->getDirection());
        if (vec3::dot(gust.direction, gust.direction) == 0.0f) gust.direction = {1, 0, 0};
        // Speed is bounded so that 2 * speed stays finite; speed^2 may overflow
        // to inf, which the per-step bound in integrate() absorbs.
        const float speed = varied(s.rng, w->getSpeed(), w->getGustiness());
        gust.speed = speed > 0.0f ? std::min(speed, std::numeric_limits<float>::max() / 4.0f) : 0.0f;
        gust.pressure = gust.speed > 0.0f ? std::pow(10.0f, 2.0f * std::log10(gust.speed)) * 0.64615f : 0.0f;
        gust.turbulence = std::clamp(w->getTurbulence(), 0.0f, 1.0f);
        winds.push_back(gust);
      } else if (auto *b = dynamic_cast<const x3d::nodes::BoundedPhysicsModel *>(model.get());
                 b && b->getEnabled()) {
        if (auto *mesh = cachedMesh(b->getGeometry()); mesh && mesh->mesh.topology == extract::Topology::Triangles)
          bounds.push_back(mesh->boundary(b->getGeometry().get()));
      }
    }
    if (auto *v = dynamic_cast<const x3d::nodes::VolumeEmitter *>(emitter))
      if (auto *mesh = emitterMesh(*v, true)) bounds.push_back(mesh->boundary());
    if (dt > 0.0) {
      const int steps = static_cast<int>(std::clamp(std::ceil(dt * 60.0), 1.0, 600.0));
      const auto h = static_cast<float>(dt / steps);
      for (int i = 0; i < steps; ++i) integrate(ps, s, h, winds, bounds);
    }

    // Death, then the maxParticles cap (oldest first).
    std::erase_if(s.particles, [](const Particle &p) { return p.age >= p.lifetime; });
    if (s.particles.size() > maxParticles) {
      std::stable_sort(s.particles.begin(), s.particles.end(),
                       [](const Particle &a, const Particle &b) { return a.age < b.age; });
      s.particles.resize(maxParticles);
    }
    // A one-shot emitter stops once its cohort has expired. Suspending
    // creation explicitly keeps an enabled particle system active.
    const bool exhausted = explosion && hadExploded && s.particles.empty() && ps.getCreateParticles();
    setActive(emitter && !exhausted);
    rebuildFrame(ps, s);
  }

  struct ColorSegment {
    Hsv first;
    Hsv last;
    float hueDelta;
  };

  // §40.4.5 ramps: colour interpolated in HSV (alpha linearly) and held after
  // the last key; texture coordinates step from key to key.
  static void rebuildFrame(const x3d::nodes::ParticleSystem &ps, State &s) {
    extract::ParticleFrame &f = s.frame;
    const std::size_t count = s.particles.size();
    if (!count) f = {};
    s.pickMesh.reset();
    f.type = extract::particleGeometryOf(ps.getGeometryType());
    if (!count) return;
    const MFFloat &colorKey = ps.getColorKey();
    std::vector<SFColorRGBA> ramp;
    if (auto *c = dynamic_cast<const x3d::nodes::Color *>(ps.getColor().get()))
      for (const SFColor &v : c->getColor()) ramp.push_back({v.r, v.g, v.b, 1.0f});
    else if (auto *ca = dynamic_cast<const x3d::nodes::ColorRGBA *>(ps.getColor().get()))
      ramp = ca->getColor();
    const std::size_t colorKeys = std::min(colorKey.size(), ramp.size());
    std::vector<ColorSegment> colorSegments;
    if (colorKeys > 1) {
      colorSegments.reserve(colorKeys - 1);
      Hsv previous = rgbToHsv({ramp[0].r, ramp[0].g, ramp[0].b});
      for (std::size_t i = 1; i < colorKeys; ++i) {
        const SFColorRGBA &next = ramp[i];
        const Hsv hsv = rgbToHsv({next.r, next.g, next.b});
        Hsv first = previous, last = hsv;
        // Match lerpColorHsv's achromatic endpoints and shorter hue arc.
        if (first.s <= 0.0f) first.h = last.h;
        if (last.s <= 0.0f) last.h = first.h;
        float hueDelta = last.h - first.h;
        if (hueDelta > 180.0f) hueDelta -= 360.0f;
        else if (hueDelta < -180.0f) hueDelta += 360.0f;
        colorSegments.push_back({first, last, hueDelta});
        previous = hsv;
      }
    }
    const std::size_t perKey = f.type == extract::ParticleGeometry::Line ? 2
        : (f.type == extract::ParticleGeometry::Quad || f.type == extract::ParticleGeometry::Triangle) ? 4 : 0;
    const MFFloat &texKey = ps.getTexCoordKey();
    MFVec2f texPoints;
    if (auto *tc = dynamic_cast<const x3d::nodes::TextureCoordinate *>(ps.getTexCoord().get()))
      texPoints = tc->getPoint();
    const std::size_t texKeys = perKey ? std::min(texKey.size(), texPoints.size() / perKey) : 0;
    f.positions.resize(count);
    f.velocities.resize(count);
    f.sizes.resize(count);
    f.ages.resize(count);
    f.lifetimes.resize(count);
    f.colors.resize(colorKeys ? count : 0);
    f.texCoords.resize(texKeys ? count : 0);
    for (std::size_t i = 0; i < count; ++i) {
      const Particle &p = s.particles[i];
      f.positions[i] = p.position;
      f.velocities[i] = p.velocity;
      f.sizes[i] = p.size;
      f.ages[i] = p.age;
      f.lifetimes[i] = p.lifetime;
      // Particles born in a burst share an age. Both ramps depend only on
      // that age and this frame's keys and values.
      if (i && p.age == f.ages[i - 1]) {
        if (colorKeys) f.colors[i] = f.colors[i - 1];
        if (texKeys) f.texCoords[i] = f.texCoords[i - 1];
        continue;
      }
      if (colorKeys > 0) f.colors[i] = rampColor(colorKey, ramp, colorSegments, colorKeys, p.age);
      if (texKeys > 0) {
        std::size_t key = 0;
        while (key + 1 < texKeys && texKey[key + 1] <= p.age) ++key;
        std::array<SFVec2f, 4> corners{};
        for (std::size_t k = 0; k < perKey; ++k) corners[k] = texPoints[key * perKey + k];
        f.texCoords[i] = corners;
      }
    }
  }

  static SFColorRGBA rampColor(const MFFloat &key, const std::vector<SFColorRGBA> &value,
                              const std::vector<ColorSegment> &segments, std::size_t n, float age) {
    if (n == 1 || age <= key[0]) return value[0];
    if (age >= key[n - 1]) return value[n - 1];
    std::size_t i = 0;
    while (i + 2 < n && key[i + 1] <= age) ++i;
    const float span = key[i + 1] - key[i];
    const float t = span > 0.0f ? (age - key[i]) / span : 1.0f;
    const ColorSegment &segment = segments[i];
    float hue = segment.first.h + segment.hueDelta * t;
    if (!(hue > -360.0f && hue < 360.0f)) hue = std::fmod(hue, 360.0f);
    if (hue < 0.0f) hue += 360.0f;
    const SFColor rgb = hsvToRgb({hue, lerpf(segment.first.s, segment.last.s, t),
                                 lerpf(segment.first.v, segment.last.v, t)});
    return {rgb.r, rgb.g, rgb.b, value[i].a + (value[i + 1].a - value[i].a) * t};
  }

  struct EmitterMesh {
    SFNode coord;
    MFInt32 coordIndex;
    ParticleMesh data;
  };

  std::uint32_t seed_;
  std::uint32_t order_ = 0;
  const geo::GeoProjection *projection_ = nullptr;
  OrderedNodeMap<x3d::nodes::ParticleSystem, State> states_;
  X3DExecutionContext::ListenerId meshListener_ = 0;
  struct CachedMesh {
    std::weak_ptr<const X3DNode> owner;
    ParticleMesh data;
  };
  mutable std::unordered_map<const X3DNode *, CachedMesh> meshes_;
  mutable std::unordered_map<const X3DNode *, EmitterMesh> emitterMeshes_;
};

/**
 * @brief Register `sim` with `ctx`: as a System (attach/detach), as the
 *        post-cascade step, and as the pick and bounds source for particles.
 */
inline void installParticleSystems(const std::shared_ptr<ParticleSystemSim> &sim,
                                   X3DExecutionContext &ctx) {
  ctx.addSystem(sim);
  ctx.addPostCascadeHook([sim](X3DExecutionContext &c) {
    sim->step(c);
    c.process();
  }, X3DExecutionContext::PostCascadePhase::Particles);
  ctx.setParticleBoundsSource([weak = std::weak_ptr<ParticleSystemSim>(sim)](const X3DNode *node) {
    const auto s = weak.lock();
    return s ? s->bounds(node) : Aabb{};
  });
  ctx.setParticlePickSource(
      [weak = std::weak_ptr<ParticleSystemSim>(sim)](const X3DNode *node) {
        const auto s = weak.lock();
        return s ? s->pickMesh(node) : nullptr;
      });
}

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PARTICLE_SYSTEM_SIM_HPP
