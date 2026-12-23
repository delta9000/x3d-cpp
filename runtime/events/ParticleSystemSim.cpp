#include "ParticleSystemSim.hpp"

#include "Aabb.hpp"
#include "CollisionIndex.hpp"
#include "Interpolation.hpp"
#include "MeshBuilder.hpp"
#include "NodeKind.hpp"
#include "Vec3.hpp"
#include "X3DExecutionContext.hpp"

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
#include <array>
#include <cmath>
#include <utility>
#include <functional>
#include <queue>

namespace x3d::runtime {

namespace {

// Reflections a particle makes in one sub-step; past them it waits at the
// last surface for the next one.
constexpr int kMaxBounces = 8;
constexpr double kMaxParticleSteps = 1 << 22; // per system and tick

// How far a particle at `p` keeps off a surface, so that rounding never puts
// it on the other side.
float clearance(const SFVec3f &p) {
  const float far = std::max({std::fabs(p.x), std::fabs(p.y), std::fabs(p.z)});
  return std::max(1e-5f, 8 * std::numeric_limits<float>::epsilon() * far);
}

// A few steps between floats near `at`.
float floatSteps(float at) { return 4 * std::numeric_limits<float>::epsilon() * std::fabs(at); }

bool inFloatRange(const SFVec3f &v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

} // namespace

struct ParticleSystemSim::ColorSegment {
  Hsv first;
  Hsv last;
  float hueDelta;
};

ParticleSystemSim::ParticleSystemSim(std::uint32_t seed, std::size_t maxParticles)
    : seed_(seed), maxParticles_(maxParticles) {}

ParticleSystemSim::~ParticleSystemSim() { retireCallbacksBeforeDestruction(); }

void ParticleSystemSim::attach(X3DNode *node, X3DExecutionContext &ctx) {
  if (!hasNodeKind(node, kKindParticleSystem)) return;
  if (auto *ps = dynamic_cast<x3d::nodes::ParticleSystem *>(node); ps && !states_.contains(ps)) {
    State state;
    state.rng.seed(seed_ + order_++);
    states_.try_emplace(ps, std::move(state));
    if (!meshListener_) {
      meshListener_ = ctx.addFieldWriteListener(
          ctx.guardCallback(*this, [this](const FieldAddress &a) { onWrite(a); }));
    }
  }
}

void ParticleSystemSim::detach(X3DNode *node, X3DExecutionContext &ctx) {
  if (states_.erase(dynamic_cast<x3d::nodes::ParticleSystem *>(node)) && states_.empty()) {
    ctx.removeListener(meshListener_);
    meshListener_ = 0;
    // Geometry may change while no particle system is attached.
    invalidateMeshes();
  }
}

void ParticleSystemSim::onWrite(const FieldAddress &a) {
  if (hasNodeKind(a.node, kKindPickMeshSource)) geometryWritten(a.node);
  // A system switched off and on again between two steps restarts too.
  if (a.field == "enabled" && hasNodeKind(a.node, kKindParticleSystem)) {
    auto *ps = dynamic_cast<x3d::nodes::ParticleSystem *>(a.node);
    if (const auto it = states_.find(ps); it != states_.end() && !ps->getEnabled())
      restart(it->second);
  }
}

void ParticleSystemSim::restart(State &s) {
  s.particles.clear();
  s.last = std::numeric_limits<double>::quiet_NaN();
  s.carry = 0.0;
  s.exploded = false;
}

void ParticleSystemSim::step(X3DExecutionContext &ctx) {
  const double now = ctx.now();
  std::size_t live = 0;
  for (const auto &entry : states_) live += entry.second.particles.size();
  for (auto &[node, state] : states_) {
    const bool had = !state.frame.empty();
    live -= state.particles.size();
    advance(*node, state, now, maxParticles_ - live, ctx);
    live += state.particles.size();
    if (had || !state.frame.empty()) ctx.markBoundsChanged(node);
  }
}

// What was made from the geometry field is stale once another node is written there.
void ParticleSystemSim::followGeometry(const x3d::nodes::ParticleSystem &ps, const State &s) {
  const X3DNode *geometry = ps.getGeometry().get();
  if (s.repeated == geometry) return;
  s.repeated = geometry;
  s.pickMesh.reset();
  s.box.reset();
}

Aabb ParticleSystemSim::bounds(const X3DNode *system) const {
  auto *ps = mutableSystem(system);
  const auto it = states_.find(ps);
  if (it == states_.end()) return {};
  followGeometry(*ps, it->second);
  if (!it->second.box) it->second.box = measure(system, it->second.frame);
  return *it->second.box;
}

Aabb ParticleSystemSim::measure(const X3DNode *system, const extract::ParticleFrame &f) const {
  Aabb box;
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

const extract::ParticleFrame *ParticleSystemSim::frame(const X3DNode *system) const {
  const auto it = states_.find(mutableSystem(system));
  return it == states_.end() ? nullptr : &it->second.frame;
}

std::shared_ptr<const extract::MeshData> ParticleSystemSim::pickMesh(const X3DNode *system) const {
  const auto *ps = dynamic_cast<const x3d::nodes::ParticleSystem *>(system);
  const auto it = states_.find(mutableSystem(system));
  if (it == states_.end() || !ps) return nullptr;
  const State &s = it->second;
  using G = extract::ParticleGeometry;
  if (s.frame.empty() || s.frame.type == G::Point || s.frame.type == G::Sprite ||
      s.frame.type == G::Line)
    return nullptr;
  followGeometry(*ps, s);
  if (!s.pickMesh) {
    const extract::MeshData *geometry = nullptr;
    if (s.frame.type == G::Geometry)
      if (const auto *mesh = cachedMesh(ps->getGeometry())) geometry = &mesh->mesh;
    s.pickMesh = std::make_shared<const extract::MeshData>(
        extract::particleMesh(s.frame, {}, geometry));
  }
  return s.pickMesh->indices.empty() ? nullptr : s.pickMesh;
}

const extract::MeshData *ParticleSystemSim::particleGeometry(const X3DNode *system) const {
  const auto *ps = dynamic_cast<const x3d::nodes::ParticleSystem *>(system);
  const auto *mesh = ps ? cachedMesh(ps->getGeometry()) : nullptr;
  return mesh ? &mesh->mesh : nullptr;
}


void ParticleSystemSim::invalidateMeshes() {
  meshes_.clear();
  emitterMeshes_.clear();
  sources_.clear();
  untracked_ = false;
  for (auto &[node, state] : states_) {
    state.pickMesh.reset();
    state.box.reset();
  }
}

bool ParticleSystemSim::Sources::include(const X3DNode *node) const {
  return !complete || std::find(nodes.begin(), nodes.end(), node) != nodes.end();
}

ParticleSystemSim::Sources ParticleSystemSim::track(const X3DNode &geometry) const {
  Sources result;
  result.nodes = CollisionIndex::geometrySources(geometry, context_->inlineScenes(), result.complete);
  sources_.insert(result.nodes.begin(), result.nodes.end());
  if (!result.complete) untracked_ = true;
  return result;
}

void ParticleSystemSim::geometryWritten(const X3DNode *written) {
  if (!CollisionIndex::changesOnlyReaders(written)) return invalidateMeshes();
  // Scenes that animate geometry the particles never read end here.
  if (!untracked_ && !sources_.contains(written)) return;
  const auto reads = [&](const auto &cached) { return cached.second.sources.include(written); };
  std::erase_if(meshes_, reads);
  std::erase_if(emitterMeshes_, reads);
  if (meshes_.empty() && emitterMeshes_.empty()) {
    sources_.clear();
    untracked_ = false;
  }
  for (auto &[node, state] : states_) {
    state.pickMesh.reset();
    state.box.reset();
  }
}

x3d::nodes::ParticleSystem *ParticleSystemSim::mutableSystem(const X3DNode *n) {
  return const_cast<x3d::nodes::ParticleSystem *>(dynamic_cast<const x3d::nodes::ParticleSystem *>(n));
}

float ParticleSystemSim::uniform(std::mt19937 &rng, float lo, float hi) {
  return std::uniform_real_distribution<float>(lo, hi)(rng);
}

float ParticleSystemSim::varied(std::mt19937 &rng, float value, float variation) {
  return value * (1.0f + variation * uniform(rng, -1.0f, 1.0f));
}

SFVec3f ParticleSystemSim::randomUnit(std::mt19937 &rng) {
  const float z = uniform(rng, -1.0f, 1.0f);
  const float phi = uniform(rng, 0.0f, 6.28318530718f);
  const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
  return {r * std::cos(phi), r * std::sin(phi), z};
}

SFVec3f ParticleSystemSim::directionOr(std::mt19937 &rng, const SFVec3f &d) {
  const SFVec3f n = vec3::normalizeOrZero(d);
  return vec3::dot(n, n) > 0.0f ? n : randomUnit(rng);
}

SFVec3f ParticleSystemSim::inCone(std::mt19937 &rng, SFVec3f axis, float angle) {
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

bool ParticleSystemSim::Boundary::inside(const SFVec3f &p, float margin) const {
  return std::fabs(p.x) < interior.x - margin && std::fabs(p.y) < interior.y - margin &&
         std::fabs(p.z) < interior.z - margin;
}

ParticleSystemSim::Boundary ParticleSystemSim::ParticleMesh::boundary(const X3DNode *geometry) {
  if (!triangles) triangles.emplace(mesh);
  Boundary result{*triangles};
  if (dynamic_cast<const x3d::nodes::Box *>(geometry)) {
    // Every corner of the cached Box gives its half extents. Leave a
    // margin for rounding in the plane test and fall back for scales
    // where the triple products in firstHit could overflow.
    const auto &c = mesh.positions.front();
    const SFVec3f half{std::fabs(c.x), std::fabs(c.y), std::fabs(c.z)};
    if (half.x < 1e12f && half.y < 1e12f && half.z < 1e12f)
      result.interior = vec3::scale(half, 1.0f - 16 * std::numeric_limits<float>::epsilon());
  }
  return result;
}

ParticleSystemSim::ParticleMesh *ParticleSystemSim::cachedMesh(const SFNode &geometry) const {
  if (!geometry || !projection_) return nullptr;
  const X3DNode *key = geometry.get();
  auto it = meshes_.find(key);
  if (it != meshes_.end() && it->second.owner.lock().get() != key) {
    meshes_.erase(it);
    it = meshes_.end();
  }
  if (it == meshes_.end())
    it = meshes_.emplace(key, CachedMesh{geometry,
                                        {extract::buildLocalMesh(key, *projection_), {}, {}},
                                        track(*key)}).first;
  return it->second.data.mesh.indices.empty() ? nullptr : &it->second.data;
}

extract::MeshData ParticleSystemSim::buildEmitterMesh(const SFNode &coord, const MFInt32 &coordIndex,
                                                     bool faces) const {
  const auto buildWith = [&](const MFInt32 &index) {
    if (faces) {
      auto set = std::make_shared<x3d::nodes::IndexedFaceSet>();
      set->setCoord(coord);
      set->setCoordIndexUnchecked(index);
      set->setSolidUnchecked(false);
      return extract::buildLocalMesh(set.get(), *projection_);
    }
    auto set = std::make_shared<x3d::nodes::IndexedLineSet>();
    set->setCoord(coord);
    set->setCoordIndexUnchecked(index);
    return extract::buildLocalMesh(set.get(), *projection_);
  };
  auto mesh = buildWith(coordIndex);
  if (mesh.indices.empty()) {
    // Indices past the last point are dropped, so a polyline is complete once
    // it has fewer segments than the indices allow. A face stays at 4096 points.
    MFInt32 sequential;
    const std::int32_t most = faces ? 4096 : 1 << 20;
    for (std::int32_t n = 4096; n <= most; n *= 16) {
      while (static_cast<std::int32_t>(sequential.size()) < n)
        sequential.push_back(static_cast<std::int32_t>(sequential.size()));
      mesh = buildWith(sequential);
      if (mesh.indices.size() / 2 + 1 < sequential.size()) break;
    }
  }
  return mesh;
}

std::optional<ParticleSystemSim::Sample> ParticleSystemSim::onSurface(std::mt19937 &rng, ParticleMesh &surface) {
  const extract::MeshData &m = surface.mesh;
  if (m.topology != extract::Topology::Triangles) return std::nullopt;
  std::vector<double> &areas = surface.measures;
  if (areas.empty()) {
    double sum = 0.0;
    areas.reserve(m.indices.size() / 3);
    for (std::size_t i = 0; i + 2 < m.indices.size(); i += 3) {
      const auto &a = m.positions[m.indices[i]], &b = m.positions[m.indices[i + 1]],
                 &c = m.positions[m.indices[i + 2]];
      sum += 0.5 * vec3::length(vec3::cross(vec3::sub(b, a), vec3::sub(c, a)));
      areas.push_back(sum);
    }
  }
  const double total = areas.empty() ? 0.0 : areas.back();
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

std::optional<SFVec3f> ParticleSystemSim::onPolyline(std::mt19937 &rng, ParticleMesh &line) {
  const extract::MeshData &m = line.mesh;
  std::vector<double> &lengths = line.measures;
  if (lengths.empty()) {
    double sum = 0.0;
    lengths.reserve(m.indices.size() / 2);
    for (std::size_t i = 0; i + 1 < m.indices.size(); i += 2) {
      sum += vec3::length(vec3::sub(m.positions[m.indices[i + 1]], m.positions[m.indices[i]]));
      lengths.push_back(sum);
    }
  }
  if (lengths.empty()) return std::nullopt;
  const double total = lengths.back();
  if (!(total > 0.0)) return m.positions[m.indices[0]];
  const double pick = uniform(rng, 0.0f, 1.0f) * total;
  const auto seg = static_cast<std::size_t>(std::min<std::ptrdiff_t>(
      std::lower_bound(lengths.begin(), lengths.end(), pick) - lengths.begin(),
      static_cast<std::ptrdiff_t>(lengths.size()) - 1));
  const SFVec3f &a = m.positions[m.indices[2 * seg]], &b = m.positions[m.indices[2 * seg + 1]];
  return vec3::add(a, vec3::scale(vec3::sub(b, a), uniform(rng, 0.0f, 1.0f)));
}

ParticleSystemSim::Sample ParticleSystemSim::sampleEmitter(const x3d::nodes::X3DParticleEmitterNode &e, std::mt19937 &rng) const {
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
    if (auto *mesh = emitterMesh(*l, false))
      if (auto at = onPolyline(rng, *mesh)) s.position = *at;
    s.direction = directionOr(rng, l->getDirection());
  } else if (auto *sf = dynamic_cast<const x3d::nodes::SurfaceEmitter *>(&e)) {
    // The surface normal; a non-solid surface emits from a random side.
    if (auto *mesh = cachedMesh(sf->getSurface())) {
      if (auto at = onSurface(rng, *mesh)) {
        s = *at;
        if (!mesh->mesh.solid && uniform(rng, 0.0f, 1.0f) < 0.5f) s.direction = vec3::scale(s.direction, -1.0f);
        s.position = vec3::add(s.position, vec3::scale(s.direction, clearance(s.position)));
      }
    } else {
      s.direction = randomUnit(rng);
    }
  } else if (auto *v = dynamic_cast<const x3d::nodes::VolumeEmitter *>(&e)) {
    // A point on the volume's surface, heading to the internal or external side.
    s.direction = directionOr(rng, v->getDirection());
    if (auto *mesh = emitterMesh(*v, true)) {
      if (auto at = onSurface(rng, *mesh)) {
        s.position = at->position;
        const float side = vec3::dot(s.direction, at->direction);
        // Born on the side it heads to: the volume's surface reflects it from there.
        s.position = vec3::add(s.position, vec3::scale(at->direction, (v->getInternal() ? -1.0f : 1.0f) *
                                                                          clearance(s.position)));
        if ((v->getInternal() && side > 0.0f) || (!v->getInternal() && side < 0.0f))
          s.direction = vec3::sub(s.direction, vec3::scale(at->direction, 2.0f * side));
      }
    }
  }
  return s;
}

void ParticleSystemSim::spawn(const x3d::nodes::ParticleSystem &ps, const x3d::nodes::X3DParticleEmitterNode &e,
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

void ParticleSystemSim::bounce(const std::vector<Boundary> &bounds, Particle &p, SFVec3f start) {
  // Many steps never come near a surface. The margin exceeds what `gap` and
  // `past` below add to the travel.
  const auto larger = [](const SFVec3f &v) { return std::max({std::fabs(v.x), std::fabs(v.y), std::fabs(v.z)}); };
  const float margin = 2e-5f + 32 * std::numeric_limits<float>::epsilon() * std::max(larger(start), larger(p.position)) +
                       2e-4f * larger(vec3::sub(p.position, start));
  const SFVec3f lo{std::min(start.x, p.position.x) - margin, std::min(start.y, p.position.y) - margin,
                   std::min(start.z, p.position.z) - margin};
  const SFVec3f hi{std::max(start.x, p.position.x) + margin, std::max(start.y, p.position.y) + margin,
                   std::max(start.z, p.position.z) + margin};
  if (std::none_of(bounds.begin(), bounds.end(), [&](const Boundary &b) {
        return !(b.inside(start, margin) && b.inside(p.position, margin)) && b.triangles.reaches(lo, hi);
      }))
    return;
  // Every start below is on the near side of the surfaces, so any hit past it
  // counts. Only a newborn may start on one: its emitter can lie on the boundary.
  for (int k = 0;; ++k) {
    const SFVec3f travel = vec3::sub(p.position, start);
    const float length = vec3::length(travel);
    if (!(length > 0.0f) || !std::isfinite(length)) return;
    // A particle that ends its step this close to a surface already reflects:
    // from closer, the next step could start past it.
    const float gap = std::max(std::max(clearance(start), clearance(p.position)), 4e-5f * length);
    // Along a surface that adds less than a float step towards it, so every
    // moving coordinate also goes on by a few of those.
    const auto past = [&](float at, float d) {
      return d * (1.0f + gap / length) +
             (d == 0.0f ? 0.0f : std::copysign(floatSteps(at), d));
    };
    const SFVec3f reach{past(p.position.x, travel.x), past(p.position.y, travel.y), past(p.position.z, travel.z)};
    const SFVec3f end = vec3::add(start, reach);
    std::optional<TriangleSegmentIndex::Hit> hit;
    for (const Boundary &b : bounds) {
      if (b.inside(start, gap) && b.inside(p.position, gap)) continue;
      const auto h = b.triangles.firstHit(start, end, k == 0 && p.age == 0.0f ? 1e-5f : 0.0f);
      if (h && (!hit || h->t < hit->t)) hit = h;
    }
    if (!hit) return;
    // The surface normal on the side the particle came from.
    const SFVec3f n = vec3::dot(hit->normal, travel) > 0.0f ? vec3::scale(hit->normal, -1.0f) : hit->normal;
    const auto reflect = [&n](const SFVec3f &v) {
      return vec3::sub(v, vec3::scale(n, 2.0f * vec3::dot(v, n)));
    };
    const SFVec3f impact = vec3::add(start, vec3::scale(reach, hit->t));
    // Continue from where the particle was still `gap` off this surface, and at
    // least a few float steps back in every coordinate, for a surface it was
    // about to reach next. The way there was clear, so this point is on the
    // right side of every surface.
    float back = gap / std::max(-vec3::dot(n, travel), 1e-6f * length); // of the travel
    for (const auto &[at, d] : {std::pair{impact.x, reach.x}, {impact.y, reach.y}, {impact.z, reach.z}})
      if (d != 0.0f) back = std::max(back, floatSteps(at) / std::fabs(d));
    start = vec3::add(start, vec3::scale(reach, std::max(0.0f, hit->t - back)));
    p.velocity = reflect(p.velocity);
    if (k + 1 == kMaxBounces) {
      p.position = start;
      return;
    }
    const float left = std::max(0.0f, length - hit->t * vec3::length(reach)) / length;
    p.position = vec3::add(impact, reflect(vec3::scale(travel, left)));
    const float off = vec3::dot(vec3::sub(p.position, impact), n);
    if (off < gap) p.position = vec3::add(p.position, vec3::scale(n, gap - off));
  }
}

void ParticleSystemSim::integrate(const x3d::nodes::ParticleSystem &ps, State &s, float h,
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
    if (!bounds.empty()) bounce(bounds, p, start);
    p.age += elapsed;
  }
}

// Births are spread over the last `window` seconds of a step of `dt`. Each new
// particle starts at the emitter and only integrates the part of the step after
// its birth. One is born only while fewer than `maxParticles` live at that
// moment, so those that die within the step make room.
void ParticleSystemSim::emit(const x3d::nodes::ParticleSystem &ps,
                             const x3d::nodes::X3DParticleEmitterNode &emitter, State &s, double dt,
                             double window, std::size_t maxParticles) const {
  // At most what one window can hold, whatever the lifetime.
  s.carry = std::min(s.carry + window * double(maxParticles) / double(ps.getParticleLifetime()),
                     2.0 * double(maxParticles) + 1.0);
  const auto count = static_cast<std::size_t>(s.carry);
  s.carry -= double(count);
  if (count == 0) return;
  std::size_t alive = s.particles.size();
  std::priority_queue<double, std::vector<double>, std::greater<>> deaths; // within the step
  for (const Particle &p : s.particles)
    if (const double left = double(p.lifetime) - p.age; left < dt) deaths.push(left);
  for (std::size_t k = 0; k < count; ++k) {
    const double birth = dt - window + window * double(k + 1) / double(count + 1);
    for (; !deaths.empty() && deaths.top() <= birth; deaths.pop()) --alive;
    if (alive >= maxParticles) continue;
    spawn(ps, emitter, s, static_cast<float>(birth));
    ++alive;
    if (const double death = birth + s.particles.back().lifetime; death < dt) deaths.push(death);
  }
}

void ParticleSystemSim::advance(x3d::nodes::ParticleSystem &ps, State &s, double now, std::size_t room,
                                X3DExecutionContext &ctx) {
  projection_ = &ctx.geoProjection();
  context_ = &ctx;
  auto *emitter = dynamic_cast<const x3d::nodes::X3DParticleEmitterNode *>(ps.getEmitter().get());
  const bool enabled = ps.getEnabled();
  const auto setActive = [&](bool active) {
    if (ps.getIsActive() != active) ctx.postOutputEvent(&ps, "isActive", std::any(SFBool{active}));
  };
  // enabled FALSE removes every particle; TRUE restarts from local time zero.
  if (!enabled) {
    restart(s);
    setActive(false);
    rebuildFrame(ps, s);
    return;
  }
  if (std::isnan(s.last)) s.keysAreFractions = ctx.declaresVersion(ps, {4, 1});
  double dt = std::isnan(s.last) ? 0.0 : std::max(0.0, now - s.last);
  s.last = now;
  if (s.emitter.lock() != ps.getEmitter()) {
    s.emitter = ps.getEmitter();
    s.exploded = false;
  }
  // Only what is still alive at the end of the step shows: after a long pause
  // the simulation starts one lifetime before now.
  const double lifetime = std::max(0.0f, ps.getParticleLifetime());
  const double newest = 1.001 * lifetime * (1.0 + std::fabs(double(ps.getLifetimeVariation())));
  if (dt > newest) {
    double longest = newest;
    for (const Particle &p : s.particles) longest = std::max(longest, 1.001 * (double(p.lifetime) - p.age));
    dt = std::min(dt, longest);
  }

  const bool explosion = dynamic_cast<const x3d::nodes::ExplosionEmitter *>(emitter) != nullptr;
  const bool hadExploded = s.exploded;

  // Generation.
  const auto maxParticles = std::min(
      room, static_cast<std::size_t>(std::clamp(ps.getMaxParticles(), 0, kMaxParticlesPerSystem)));
  if (emitter && ps.getCreateParticles() && emitter->getOn()) {
    if (explosion) {
      if (!s.exploded) {
        while (s.particles.size() < maxParticles) spawn(ps, *emitter, s, 0.0f);
        s.exploded = true;
      }
    } else if (lifetime > 0.0 && dt > 0.0) {
      emit(ps, *emitter, s, dt, std::min(dt, newest), maxParticles);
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
    // After a long pause a large system takes longer steps, so catching up
    // costs a bounded number of particle steps.
    const double most = std::clamp(kMaxParticleSteps / std::max(1.0, double(s.particles.size())), 1.0, 600.0);
    const int steps = static_cast<int>(std::clamp(std::ceil(dt * 60.0), 1.0, most));
    const auto h = static_cast<float>(dt / steps);
    for (int i = 0; i < steps; ++i) integrate(ps, s, h, winds, bounds);
  }

  // Death, then the maxParticles cap (oldest first). A particle that a huge
  // speed or force threw out of float range is gone too.
  std::erase_if(s.particles, [](const Particle &p) {
    return p.age >= p.lifetime || !inFloatRange(p.position) || !inFloatRange(p.velocity);
  });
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

void ParticleSystemSim::rebuildFrame(const x3d::nodes::ParticleSystem &ps, State &s) {
  extract::ParticleFrame &f = s.frame;
  const std::size_t count = s.particles.size();
  if (!count) f = {};
  s.pickMesh.reset();
  s.box.reset();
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
  float lastKey = 0.0f;
  for (std::size_t i = 0; i < count; ++i) {
    const Particle &p = s.particles[i];
    f.positions[i] = p.position;
    f.velocities[i] = p.velocity;
    f.sizes[i] = p.size;
    f.ages[i] = p.age;
    f.lifetimes[i] = p.lifetime;
    // Particles born in a burst share an age. Both ramps depend only on
    // that key value and this frame's keys and values.
    const float at = !s.keysAreFractions ? p.age : p.lifetime > 0 ? p.age / p.lifetime : 0.0f;
    const float previous = std::exchange(lastKey, at);
    if (i && at == previous) {
      if (colorKeys) f.colors[i] = f.colors[i - 1];
      if (texKeys) f.texCoords[i] = f.texCoords[i - 1];
      continue;
    }
    if (colorKeys > 0) f.colors[i] = rampColor(colorKey, ramp, colorSegments, colorKeys, at);
    if (texKeys > 0) {
      std::size_t key = 0;
      while (key + 1 < texKeys && texKey[key + 1] <= at) ++key;
      std::array<SFVec2f, 4> corners{};
      for (std::size_t k = 0; k < perKey; ++k) corners[k] = texPoints[key * perKey + k];
      f.texCoords[i] = corners;
    }
  }
}

SFColorRGBA ParticleSystemSim::rampColor(const MFFloat &key, const std::vector<SFColorRGBA> &value,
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

void installParticleSystems(const std::shared_ptr<ParticleSystemSim> &sim,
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
