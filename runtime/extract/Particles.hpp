// §40 particle state for renderers: the per-frame particle set of one
// ParticleSystem (ParticleFrame) and its expansion into an ordinary MeshData
// (particleMesh) for each geometryType. Positions are in the ParticleSystem's
// local frame, so a renderer draws the mesh with the placement's world matrix.
#ifndef X3D_RUNTIME_EXTRACT_PARTICLES_HPP
#define X3D_RUNTIME_EXTRACT_PARTICLES_HPP

#include "RenderItemMesh.hpp"

#include <array>
#include <cstddef>
#include <string>
#include <vector>

namespace x3d::runtime::extract {

/** @brief ParticleSystem.geometryType. An unknown token reads as Quad. */
enum class ParticleGeometry { Line, Point, Quad, Sprite, Triangle, Geometry };

ParticleGeometry particleGeometryOf(const std::string &token);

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
MeshData particleMesh(const ParticleFrame &f, const ParticleView &view = {},
                      const MeshData *geometry = nullptr, bool rampColors = true);

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_PARTICLES_HPP
