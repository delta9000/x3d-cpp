// Local, unpacked mesh data shared by tessellation and renderers.
#ifndef X3D_RUNTIME_EXTRACT_RENDERITEMMESH_HPP
#define X3D_RUNTIME_EXTRACT_RENDERITEMMESH_HPP

#include "CoreTypes.hpp"
#include "FontMetrics.hpp"
#include "Splats.hpp"
#include "Topology.hpp"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace x3d::runtime::extract {

// Geometry stays in its local frame; RenderItem supplies the per-path transform.
// Indices are always populated, including the trivial run for expanded meshes.
// UVs use a bottom-left origin without a V flip.
// Lines use consecutive index pairs; points use one index per vertex. A segment
// that starts at the previous one's end index continues its polyline, and a line
// pattern (§12.4.4) carries on across the two.
// Without normals, use an unlit shader and omit normal-matrix/light uniforms.
// Lines and points with authored normals can be lit (§11.2.2.5); all line/point
// meshes disable culling with solid=false.
struct MeshData {
  std::vector<SFVec3f> positions;
  std::vector<std::uint32_t> indices; // always populated (0..N-1 when expanded).
  std::vector<SFVec3f> normals;
  // X3D 4.1 Tangent: the authored tangent of each emitted position, xyz plus
  // the bitangent sign in w (the glTF TANGENT layout). Parallel to `positions`
  // when the geometry's tangent node resolved for every corner; empty
  // otherwise (never generated).
  std::vector<SFVec4f> tangents;
  // Primary surface coordinates, or atlas coordinates for Text glyphs.
  std::vector<SFVec2f> texcoords;
  // Appearance texture coordinates, including the independent Text mapping.
  std::vector<std::vector<SFVec2f>> texcoordSets;
  // §33 TextureCoordinate3D / TextureCoordinate4D (divided by w): the authored
  // 3D texture coordinate of each emitted position, parallel to `positions`;
  // empty when the geometry has none. texCoords3Of() (Texture3D.hpp) supplies
  // the §33.2.4 default otherwise. `texcoords` keeps their (s, t).
  std::vector<SFVec3f> texcoords3;
  // Authored 3D channels in MultiTextureCoordinate order. Empty entries
  // preserve the positions of 2D and generated channels.
  std::vector<std::vector<SFVec3f>> texcoordSets3;
  // §33.4.5 the fourth component of a TextureCoordinate4D, for faces on which
  // it varies. The coordinates above are already divided by it, which is exact
  // only at the vertices: interpolate coordinate * weight and weight, then
  // divide. The first list belongs to `texcoords` and `texcoords3`, the others
  // to each of `texcoordSets`. An empty list means that every weight is 1.
  std::vector<float> texcoordWeights;
  std::vector<std::vector<float>> texcoordSetWeights;
  std::vector<SFColorRGBA> colors;
  // §24.4.3 FogCoordinate: the authored fog depth of each emitted position, in
  // [0,1] (0 = unfogged, 1 = the fog colour), replacing the depth derived from
  // the viewer distance and visibilityRange. Parallel to `positions` when the
  // geometry's fogCoord holds depths; empty otherwise. A short list repeats
  // its last value; extra values are ignored.
  std::vector<float> fogDepths;

  // X3D §31.4.2 custom per-vertex streams. Values are vertex-major, with
  // `components` floats per emitted position; `name` is the shader attribute
  // name authored on the X3DVertexAttributeNode.
  struct VertexAttribute {
    std::string name;
    std::uint32_t components = 0;
    std::vector<float> values;
  };
  std::vector<VertexAttribute> vertexAttributes;

  // Source lattice id per expanded corner, e.g. row*xDim+col for height grids.
  // Smoothing uses these ids to recover adjacency without merging distinct
  // coincident vertices. Empty when the geometry has no shared lattice.
  std::vector<std::uint32_t> latticeIndex;
  // Source Coordinate and Normal indices for each expanded corner (§26.3.2).
  std::vector<std::uint32_t> sourceCoordIndex;
  std::vector<std::uint32_t> sourceNormalIndex;

  Topology topology = Topology::Triangles;
  bool ccw = true;        // winding: X3D default true (CCW front).
  bool solid = true;      // solid=true => back-face cullable.
  bool hasNormals = false;
  bool hasTangents = false; // `tangents` is parallel to `positions`.
  bool hasColors = false; // per-vertex Color present => OVERRIDES Material diffuse.
  // The colours come from a ColorRGBA node (or carry their own opacity, as
  // splats and particles do): their alpha replaces the material's
  // 1 - transparency. A Color node replaces only the colour and the alpha in
  // `colors` is a filler 1 (§17.2.2.3 applyColorPerVertex).
  bool colorsHaveAlpha = false;

  // set to true for meshes produced by the Text extraction
  // path (TextExtract.hpp). Each glyph is a quad: 4 positions in the XY plane
  // (Z=0, in the Text node's local frame), 4 atlas texcoords from
  // GlyphMetrics::{u0,v0,u1,v1}, 6 indices (two CCW triangles). Text consumers
  // bind the host atlas named by atlas; texcoords here are glyph-atlas UVs.
  bool isGlyphMesh = false;
  std::optional<GlyphAtlasId> atlas; // Present only for textured glyph meshes.
  std::uint64_t atlasRevision = 0;  // Revision within the SceneExtractor.

  // X3D 4.1 GaussianSplats (Splats.hpp): present only on the point mesh of a
  // GaussianSplats placement, parallel to `positions` (the splat centres).
  std::optional<SplatData> splats;

  // The geometry would exceed MeshBuildOptions::maxMeshVertices, so nothing
  // was built. SceneExtractor counts it in droppedForSize() and marks the
  // delta truncated.
  bool droppedForSize = false;
};

/// Barycentric weights `w` of a triangle for the coordinates that `weights`
/// (MeshData::texcoordWeights or one list of texcoordSetWeights) belongs to.
inline SFVec3f texcoordBarycentric(const std::vector<float> &weights, const SFVec3f &w,
                                   std::uint32_t a, std::uint32_t b, std::uint32_t c) {
  if (weights.size() <= std::max({a, b, c})) return w;
  const SFVec3f q{w.x * weights[a], w.y * weights[b], w.z * weights[c]};
  const float sum = q.x + q.y + q.z;
  return sum != 0.0f ? SFVec3f{q.x / sum, q.y / sum, q.z / sum} : w;
}

/// `mesh` with empty positions, normals and tangents, for a caller that
/// writes all three. Naming every member makes a new one a compile error here.
inline MeshData withoutSkinnedStreams(const MeshData &mesh) {
  const auto &[positions, indices, normals, tangents, texcoords, texcoordSets, texcoords3,
               texcoordSets3, texcoordWeights, texcoordSetWeights, colors, fogDepths,
               vertexAttributes, latticeIndex, sourceCoordIndex, sourceNormalIndex, topology, ccw,
               solid, hasNormals, hasTangents, hasColors, colorsHaveAlpha, isGlyphMesh, atlas,
               atlasRevision, splats, droppedForSize] = mesh;
  (void)positions, (void)normals, (void)tangents;
  return {{}, indices, {}, {}, texcoords, texcoordSets, texcoords3, texcoordSets3,
          texcoordWeights, texcoordSetWeights, colors, fogDepths, vertexAttributes, latticeIndex,
          sourceCoordIndex, sourceNormalIndex, topology, ccw, solid, hasNormals, hasTangents, hasColors, colorsHaveAlpha, isGlyphMesh, atlas,
          atlasRevision, splats, droppedForSize};
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_RENDERITEMMESH_HPP
