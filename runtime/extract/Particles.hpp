// §40 particle state for renderers: the per-frame particle set of one
// ParticleSystem (ParticleFrame) and its expansion into an ordinary MeshData
// (particleMesh) for each geometryType. Positions are in the ParticleSystem's
// local frame, so a renderer draws the mesh with the placement's world matrix.
#ifndef X3D_RUNTIME_EXTRACT_PARTICLES_HPP
#define X3D_RUNTIME_EXTRACT_PARTICLES_HPP

#include "RenderItemMesh.hpp"
#include "Vec3.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <numeric>
#include <string>
#include <vector>

namespace x3d::runtime::extract {

/** @brief ParticleSystem.geometryType. An unknown token reads as Quad. */
enum class ParticleGeometry { Line, Point, Quad, Sprite, Triangle, Geometry };

inline ParticleGeometry particleGeometryOf(const std::string &token) {
  if (token == "LINE") return ParticleGeometry::Line;
  if (token == "POINT") return ParticleGeometry::Point;
  if (token == "SPRITE") return ParticleGeometry::Sprite;
  if (token == "TRIANGLE") return ParticleGeometry::Triangle;
  if (token == "GEOMETRY") return ParticleGeometry::Geometry;
  return ParticleGeometry::Quad;
}

/** @brief The particle placement on a RenderItem (§40): the ParticleSystem and
 *         its geometryType. The particles themselves change every tick; read
 *         them with SceneExtractor::particleFrame / particleMesh. */
struct ParticleDesc {
  const X3DNode *node = nullptr;
  ParticleGeometry type = ParticleGeometry::Quad;
  bool operator==(const ParticleDesc &) const = default;
};

/**
 * @brief The live particles of one ParticleSystem, parallel arrays in its
 *        local frame.
 * @details `colors` is empty without a color ramp. `texCoords` is empty
 *          without a texCoord ramp; it holds the current key's four corners
 *          (counter-clockwise from lower left) for Quad and Triangle, and the
 *          two line ends (tail, head) in [0] and [1] for Line.
 */
struct ParticleFrame {
  ParticleGeometry type = ParticleGeometry::Quad;
  std::vector<SFVec3f> positions;
  std::vector<SFVec3f> velocities;
  std::vector<SFVec2f> sizes; ///< particleSize when the particle was born.
  std::vector<float> ages;    ///< Seconds since birth.
  std::vector<float> lifetimes;
  std::vector<SFColorRGBA> colors;
  std::vector<std::array<SFVec2f, 4>> texCoords;

  std::size_t size() const { return positions.size(); }
  bool empty() const { return positions.empty(); }
};

/** @brief The camera's right and up axes in the ParticleSystem's local frame,
 *         which orient Sprite quads toward the viewer. */
struct ParticleView {
  SFVec3f right{1, 0, 0};
  SFVec3f up{0, 1, 0};
};

/**
 * @brief Expand a frame into triangles, lines or points.
 * @details
 *   - Point: one point per particle.
 *   - Line: a segment of length size.y along the velocity, centred on the
 *     particle (+Y when the particle is at rest).
 *   - Quad, Triangle: a size.x by size.y quad in the local XY plane facing +Z,
 *     as two triangles.
 *   - Sprite: the same quad spanned by `view.right` and `view.up`, always
 *     textured with the whole texture.
 *   - Geometry: `geometry` copied to each particle position (nothing without
 *     it). The colour ramp colours copies that carry no colours of their own.
 *   Quads without a texCoord ramp map the whole texture. Ramp colours become
 *   per-vertex colours (hasColors) unless `rampColors` is false: a Material in
 *   the appearance overrides the colour ramp (§40.4.5).
 */
inline MeshData particleMesh(const ParticleFrame &f, const ParticleView &view = {},
                             const MeshData *geometry = nullptr, bool rampColors = true) {
  MeshData m;
  const bool colored = rampColors && f.colors.size() == f.size();
  const bool ramped = f.texCoords.size() == f.size();
  // The expanded primitives have consecutive indices and one shared normal.
  const auto prepare = [&](std::size_t vertices, const SFVec3f &normal) {
    m.positions.reserve(vertices);
    m.texcoords.reserve(vertices);
    if (colored) m.colors.reserve(vertices);
    m.normals.assign(vertices, normal);
    m.indices.resize(vertices);
    std::iota(m.indices.begin(), m.indices.end(), 0u);
  };
  const auto push = [&](const SFVec3f &p, SFVec2f uv, std::size_t i) {
    m.positions.push_back(p);
    m.texcoords.push_back(uv);
    if (colored) m.colors.push_back(f.colors[i]);
  };
  switch (f.type) {
  case ParticleGeometry::Point:
    m.topology = Topology::Points;
    prepare(f.size(), {0, 0, 1});
    for (std::size_t i = 0; i < f.size(); ++i) push(f.positions[i], {0.5f, 0.5f}, i);
    break;
  case ParticleGeometry::Line:
    m.topology = Topology::Lines;
    prepare(2 * f.size(), {0, 0, 1});
    for (std::size_t i = 0; i < f.size(); ++i) {
      SFVec3f dir = vec3::normalizeOrZero(f.velocities[i]);
      if (vec3::dot(dir, dir) == 0.0f) dir = {0, 1, 0};
      const SFVec3f half = vec3::scale(dir, 0.5f * f.sizes[i].y);
      const SFVec2f t0 = ramped ? f.texCoords[i][0] : SFVec2f{0, 0};
      const SFVec2f t1 = ramped ? f.texCoords[i][1] : SFVec2f{1, 0};
      push(vec3::sub(f.positions[i], half), t0, i);
      push(vec3::add(f.positions[i], half), t1, i);
    }
    break;
  case ParticleGeometry::Quad:
  case ParticleGeometry::Triangle:
  case ParticleGeometry::Sprite: {
    const bool sprite = f.type == ParticleGeometry::Sprite;
    const SFVec3f right = sprite ? vec3::normalize(view.right) : SFVec3f{1, 0, 0};
    const SFVec3f up = sprite ? vec3::normalize(view.up) : SFVec3f{0, 1, 0};
    const SFVec3f normal = vec3::normalize(vec3::cross(right, up));
    m.solid = false;
    static constexpr std::array<SFVec2f, 4> kFull{{{0, 0}, {1, 0}, {1, 1}, {0, 1}}};
    static constexpr int kCorners[6] = {0, 1, 2, 0, 2, 3};
    prepare(6 * f.size(), normal);
    for (std::size_t i = 0; i < f.size(); ++i) {
      const SFVec3f rx = vec3::scale(right, 0.5f * f.sizes[i].x);
      const SFVec3f uy = vec3::scale(up, 0.5f * f.sizes[i].y);
      const SFVec3f &c = f.positions[i];
      const std::array<SFVec3f, 4> corner{vec3::sub(vec3::sub(c, rx), uy),
                                          vec3::sub(vec3::add(c, rx), uy),
                                          vec3::add(vec3::add(c, rx), uy),
                                          vec3::add(vec3::sub(c, rx), uy)};
      const auto &uv = ramped && !sprite ? f.texCoords[i] : kFull;
      for (int k : kCorners) push(corner[k], uv[k], i);
    }
    break;
  }
  case ParticleGeometry::Geometry:
    if (!geometry) break;
    m.topology = geometry->topology;
    m.ccw = geometry->ccw;
    m.solid = geometry->solid;
    for (std::size_t i = 0; i < f.size(); ++i) {
      const auto base = static_cast<std::uint32_t>(m.positions.size());
      for (const SFVec3f &p : geometry->positions) m.positions.push_back(vec3::add(p, f.positions[i]));
      m.normals.insert(m.normals.end(), geometry->normals.begin(), geometry->normals.end());
      m.texcoords.insert(m.texcoords.end(), geometry->texcoords.begin(), geometry->texcoords.end());
      if (geometry->hasColors)
        m.colors.insert(m.colors.end(), geometry->colors.begin(), geometry->colors.end());
      else if (colored)
        m.colors.insert(m.colors.end(), geometry->positions.size(), f.colors[i]);
      for (std::uint32_t index : geometry->indices) m.indices.push_back(base + index);
    }
    m.hasColors = geometry->hasColors || colored;
    m.colorsHaveAlpha = geometry->hasColors ? geometry->colorsHaveAlpha : colored;
    m.hasNormals = geometry->hasNormals;
    if (m.normals.size() != m.positions.size()) m.normals.clear();
    if (m.texcoords.size() != m.positions.size()) m.texcoords.clear();
    return m;
  }
  m.hasColors = colored && !m.positions.empty();
  m.colorsHaveAlpha = m.hasColors; // the ramp's own alpha
  m.hasNormals = true;
  return m;
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_PARTICLES_HPP
