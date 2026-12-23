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
//   - colorKey and texCoordKey are particle ages in seconds, and fractions of
//     the particle's lifetime in a file that declares X3D 4.1.
//   - maxParticles above kMaxParticlesPerSystem (2^20) acts as that cap, so an
//     authored 2000000000 cannot allocate tens of GB in one tick. All systems
//     together hold at most kMaxParticlesPerScene (2^22).
#ifndef X3D_RUNTIME_PARTICLE_SYSTEM_SIM_HPP
#define X3D_RUNTIME_PARTICLE_SYSTEM_SIM_HPP

#include "Aabb.hpp"
#include "CoreTypes.hpp"
#include "OrderedNodeMap.hpp"
#include "Particles.hpp"
#include "TriangleSegmentIndex.hpp"
#include "X3DSystem.hpp"

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::nodes {
class ParticleSystem;
class X3DParticleEmitterNode;
} // namespace x3d::nodes

namespace x3d::runtime {

struct FieldAddress;
namespace geo { class GeoProjection; }

/// The most live particles one ParticleSystem holds, whatever its maxParticles.
inline constexpr std::int32_t kMaxParticlesPerSystem = 1 << 20;

/// The most live particles all ParticleSystems of a scene hold together. Past
/// it a system emits only as others' particles die.
inline constexpr std::size_t kMaxParticlesPerScene = std::size_t{1} << 22;

class ParticleSystemSim : public System {
public:
  /** @param seed Seeds each system's generator, so a run is reproducible.
   *  @param maxParticles The most live particles of all systems together. */
  explicit ParticleSystemSim(std::uint32_t seed = 0x5eedu,
                             std::size_t maxParticles = kMaxParticlesPerScene);
  ~ParticleSystemSim() override;

  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &ctx) override;

  /**
   * @brief Advance every system to ctx.now(): restart or clear on `enabled`,
   *        emit, apply physics, age, rebuild frames, and post isActive.
   * @details installParticleSystems() runs it after each tick's cascade.
   */
  void step(X3DExecutionContext &ctx);

  /**
   * @brief The local extent of `system`'s live particles as drawn: each
   *        particle's point, line, quad or sprite, or the geometry template
   *        placed at it. Empty without particles.
   */
  Aabb bounds(const X3DNode *system) const;

  /** @brief The live particles of `system`, or null when it is not attached. */
  const extract::ParticleFrame *frame(const X3DNode *system) const;

  /**
   * @brief The pickable particle surface of `system` (§40.4.5: QUAD, TRIANGLE
   *        and GEOMETRY particles pick; POINT, SPRITE and LINE do not), in its
   *        local frame. Null when nothing is pickable.
   */
  std::shared_ptr<const extract::MeshData> pickMesh(const X3DNode *system) const;

  /** @brief The local mesh of a GEOMETRY system's `geometry`, or null. */
  const extract::MeshData *particleGeometry(const X3DNode *system) const;

  /** @brief Drop every cached geometry mesh. */
  void invalidateMeshes();

private:
  // The map key for a lookup by const pointer.
  static x3d::nodes::ParticleSystem *mutableSystem(const X3DNode *n);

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
    bool keysAreFractions = false; // colorKey and texCoordKey (X3D 4.1 §40.4.5)
    std::weak_ptr<const X3DNode> emitter; // the one `exploded` is about
    extract::ParticleFrame frame;
    mutable std::shared_ptr<const extract::MeshData> pickMesh;
    mutable std::optional<Aabb> box;
    mutable const X3DNode *repeated = nullptr; // the geometry pickMesh and box repeat
  };

  // Uniform in [lo, hi).
  static float uniform(std::mt19937 &rng, float lo, float hi);
  static float varied(std::mt19937 &rng, float value, float variation);
  static SFVec3f randomUnit(std::mt19937 &rng);
  static SFVec3f directionOr(std::mt19937 &rng, const SFVec3f &d);
  // Uniform over the solid angle of a cone of half-angle `angle` about `axis`.
  static SFVec3f inCone(std::mt19937 &rng, SFVec3f axis, float angle);

  struct Boundary {
    const TriangleSegmentIndex &triangles;
    SFVec3f interior{0, 0, 0};

    // Whether p is at least `margin` inside a Box; false for other geometry.
    bool inside(const SFVec3f &p, float margin) const;
  };

  struct ParticleMesh {
    extract::MeshData mesh;
    std::optional<TriangleSegmentIndex> triangles;
    // Running total of triangle areas or segment lengths, filled by the first sample.
    std::vector<double> measures;

    Boundary boundary(const X3DNode *geometry = nullptr);
  };

  // The nodes a cached mesh was read from.
  struct Sources {
    std::vector<const X3DNode *> nodes;
    bool complete = true; // false: too many to list, any geometry write counts

    bool include(const X3DNode *node) const;
  };
  Sources track(const X3DNode &geometry) const;

  // Keyed by address and checked against the owner, so a node built at a
  // freed node's address never reads the old node's mesh.
  ParticleMesh *cachedMesh(const SFNode &geometry) const;
  static void followGeometry(const x3d::nodes::ParticleSystem &ps, const State &s);
  Aabb measure(const X3DNode *system, const extract::ParticleFrame &f) const;

  // A synthetic IndexedLineSet / IndexedFaceSet over an emitter's coord, so the
  // mesh builder reads every coordinate node type. Without a usable coordIndex
  // the points are taken in order.
  extract::MeshData buildEmitterMesh(const SFNode &coord, const MFInt32 &coordIndex, bool faces) const;

  template <class Emitter>
  ParticleMesh *emitterMesh(const Emitter &e, bool faces) const {
    if (!e.getCoord() || !projection_) return nullptr;
    auto it = emitterMeshes_.find(&e);
    if (it != emitterMeshes_.end() && it->second.coord == e.getCoord() &&
        it->second.coordIndex == e.getCoordIndex())
      return it->second.data.mesh.indices.empty() ? nullptr : &it->second.data;
    EmitterMesh built{e.getCoord(), e.getCoordIndex(), {}, track(*e.getCoord())};
    built.data.mesh = buildEmitterMesh(built.coord, built.coordIndex, faces);
    it = emitterMeshes_.insert_or_assign(&e, std::move(built)).first;
    return it->second.data.mesh.indices.empty() ? nullptr : &it->second.data;
  }

  struct Sample {
    SFVec3f position{0, 0, 0};
    SFVec3f direction{0, 1, 0};
  };

  // An area-weighted point on a triangle mesh, with its interpolated normal.
  static std::optional<Sample> onSurface(std::mt19937 &rng, ParticleMesh &surface);

  // A length-weighted point on a line mesh.
  static std::optional<SFVec3f> onPolyline(std::mt19937 &rng, ParticleMesh &line);

  Sample sampleEmitter(const x3d::nodes::X3DParticleEmitterNode &e, std::mt19937 &rng) const;

  void spawn(const x3d::nodes::ParticleSystem &ps, const x3d::nodes::X3DParticleEmitterNode &e,
             State &s, float birthDelay) const;

  struct Wind {
    SFVec3f direction{1, 0, 0};
    float speed = 0.0f;
    float pressure = 0.0f;
    float turbulence = 0.0f;
  };

  // Reflect a particle's step off the surfaces it meets, nearest first: the same
  // angle to the normal, the remaining travel continuing from the impact (§40.4.1).
  static void bounce(const std::vector<Boundary> &bounds, Particle &p, SFVec3f start);

  void integrate(const x3d::nodes::ParticleSystem &ps, State &s, float h,
                 const std::vector<Wind> &winds,
                 const std::vector<Boundary> &bounds) const;

  void emit(const x3d::nodes::ParticleSystem &ps, const x3d::nodes::X3DParticleEmitterNode &emitter,
            State &s, double dt, double window, std::size_t maxParticles) const;

  void onWrite(const FieldAddress &a);
  // Drop the meshes read from `written`.
  void geometryWritten(const X3DNode *written);
  static void restart(State &s);

  void advance(x3d::nodes::ParticleSystem &ps, State &s, double now, std::size_t room,
               X3DExecutionContext &ctx);

  struct ColorSegment;

  // §40.4.5 ramps: colour interpolated in HSV (alpha linearly) and held after
  // the last key; texture coordinates step from key to key.
  static void rebuildFrame(const x3d::nodes::ParticleSystem &ps, State &s);

  static SFColorRGBA rampColor(const MFFloat &key, const std::vector<SFColorRGBA> &value,
                              const std::vector<ColorSegment> &segments, std::size_t n, float age);

  struct EmitterMesh {
    SFNode coord;
    MFInt32 coordIndex;
    ParticleMesh data;
    Sources sources;
  };

  std::uint32_t seed_;
  std::size_t maxParticles_;
  std::uint32_t order_ = 0;
  const geo::GeoProjection *projection_ = nullptr;
  const X3DExecutionContext *context_ = nullptr; // set with projection_
  OrderedNodeMap<x3d::nodes::ParticleSystem, State> states_;
  std::uint64_t meshListener_ = 0;
  struct CachedMesh {
    std::weak_ptr<const X3DNode> owner;
    ParticleMesh data;
    Sources sources;
  };
  mutable std::unordered_map<const X3DNode *, CachedMesh> meshes_;
  mutable std::unordered_map<const X3DNode *, EmitterMesh> emitterMeshes_;
  // Every node in the Sources of a cached mesh, those of dropped meshes included.
  mutable std::unordered_set<const X3DNode *> sources_;
  mutable bool untracked_ = false; // some cached Sources are incomplete
};

/**
 * @brief Register `sim` with `ctx`: as a System (attach/detach), as the
 *        post-cascade step, and as the pick and bounds source for particles.
 */
void installParticleSystems(const std::shared_ptr<ParticleSystemSim> &sim,
                            X3DExecutionContext &ctx);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_PARTICLE_SYSTEM_SIM_HPP
