#include "detail/RendererDetail.hpp"

#include "HAnimSkin.hpp"
#include "RenderPlacement.hpp"
#include "Texture3D.hpp"
#include "draw_math.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace poc::detail {

using namespace x3d::core;

namespace {

// Missing vertex streams use defaults to keep a uniform attribute layout.
struct GpuVertex {
  SFVec3f pos;
  SFVec3f normal;
  SFColorRGBA color;
  SFVec2f texcoord; // X3D texture origin is bottom-left, matching GL; no flip.
  // §18.4.3 MultiTexture: UV sets 1..7 (aTexCoord1..7); a missing set repeats
  // the last authored set, so a channel beyond them samples that set, as
  // cpu_raster clamps it.
  SFVec2f texcoordSet[7];
  float fogDepth; // §24.4.3 FogCoordinate depth (aFogDepth); -1 = none.
  // §33 3D texture coordinates (aVolumeCoords): GpuMesh::volumeSets, or the
  // §33.2.4 bounding-box default first (Texture3D.hpp texCoords3Of).
  SFVec3f volumeCoords[kMaxVolumeSets];
};

// The mesh's authored 3D coordinates, and in `volumeSets` which of them each UV
// set has. Every set shares MeshData::texcoords3 unless the sets have their own.
std::vector<const std::vector<SFVec3f> *>
authoredVolumeSets(const ex::MeshData &m, std::array<int, kMaxUvSets> &volumeSets) {
  volumeSets.fill(-1);
  std::vector<const std::vector<SFVec3f> *> sets;
  for (std::size_t c = 0; c < volumeSets.size(); ++c) {
    const auto &set = m.texcoordSets3.empty()
                          ? m.texcoords3
                          : m.texcoordSets3[std::min(c, m.texcoordSets3.size() - 1)];
    if (set.empty()) continue;
    auto at = std::find(sets.begin(), sets.end(), &set);
    if (at == sets.end()) {
      if (sets.size() == kMaxVolumeSets) continue;
      at = sets.insert(sets.end(), &set);
    }
    volumeSets[c] = static_cast<int>(at - sets.begin());
  }
  return sets;
}

} // namespace

void destroySkin(GpuSkin &s) {
  glDeleteTextures(1, &s.influences);
  glDeleteTextures(1, &s.palette);
  glDeleteBuffers(1, &s.ranges);
  glDeleteBuffers(1, &s.influenceBuffer);
  glDeleteBuffers(1, &s.paletteBuffer);
  glDeleteVertexArrays(1, &s.mesh.vao);
  glDeleteBuffers(1, &s.mesh.vbo);
  glDeleteBuffers(1, &s.mesh.ebo);
}

GpuSkin uploadSkin(const ex::RenderItem &item, const ex::MeshData &mesh,
                   bool cpuFallback) {
  GpuSkin s;
  s.mesh = uploadMesh(mesh);
  s.cpuFallback = cpuFallback;
  if (cpuFallback) return s;
  const auto &b = *item.skin->binding;
  // Per corner: (offset, count) into the influence buffer for the corner's
  // source coordinate. Its normal is skinned with the same influences.
  std::vector<std::uint32_t> ranges(item.mesh->sourceCoordIndex.size() * 2);
  for (std::size_t i = 0; i < item.mesh->sourceCoordIndex.size(); ++i) {
    auto source = item.mesh->sourceCoordIndex[i];
    if (source < b.bindPositions.size() && source + 1 < b.influenceOffset.size()) {
      ranges[i * 2] = b.influenceOffset[source];
      ranges[i * 2 + 1] = b.influenceOffset[source + 1] - ranges[i * 2];
    }
  }
  glGenBuffers(1, &s.ranges);
  glBindVertexArray(s.mesh.vao);
  glBindBuffer(GL_ARRAY_BUFFER, s.ranges);
  glBufferData(GL_ARRAY_BUFFER, ranges.size() * sizeof(std::uint32_t), ranges.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(4);
  glVertexAttribIPointer(4, 2, GL_UNSIGNED_INT, 2 * sizeof(std::uint32_t), nullptr);
  glBindVertexArray(0);
  std::vector<float> pairs;
  pairs.reserve(b.influences.size() * 2);
  for (const auto &in : b.influences) {
    pairs.push_back(static_cast<float>(in.joint));
    pairs.push_back(in.weight);
  }
  glGenBuffers(1, &s.influenceBuffer);
  glBindBuffer(GL_TEXTURE_BUFFER, s.influenceBuffer);
  glBufferData(GL_TEXTURE_BUFFER, pairs.size() * sizeof(float), pairs.data(), GL_STATIC_DRAW);
  glGenTextures(1, &s.influences);
  glBindTexture(GL_TEXTURE_BUFFER, s.influences);
  glTexBuffer(GL_TEXTURE_BUFFER, GL_RG32F, s.influenceBuffer);
  glGenBuffers(1, &s.paletteBuffer);
  glGenTextures(1, &s.palette);
  return s;
}

void updateSkinPose(GpuSkin &s, const ex::RenderItem &item,
                    const x3d::runtime::geo::GeoProjection &projection) {
  if (s.cpuFallback) return;
  auto pose = x3d::runtime::hanim::evaluatePose(*item.skin->binding, projection);
  // Seven RGBA texels per joint: four matrix columns, then three columns of
  // inverse-transpose 3x3. The reference skinner uses the same inverse.
  std::vector<float> data;
  data.reserve(pose.palette.size() * 28);
  for (const auto &m : pose.palette) {
    data.insert(data.end(), m.m.begin(), m.m.end());
    auto normal = poc::normalMatrix3(x3d::runtime::Mat4::identity(), m);
    for (int c = 0; c < 3; ++c)
      for (int r = 0; r < 4; ++r)
        data.push_back(r < 3 ? normal[c * 3 + r] : 0.0f);
  }
  glBindBuffer(GL_TEXTURE_BUFFER, s.paletteBuffer);
  glBufferData(GL_TEXTURE_BUFFER, data.size() * sizeof(float), data.data(), GL_DYNAMIC_DRAW);
  glBindTexture(GL_TEXTURE_BUFFER, s.palette);
  glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, s.paletteBuffer);
}

GpuMesh uploadMesh(const ex::MeshData &m) {
  GpuMesh g;
  g.topology = m.topology;
  g.ccw = m.ccw;
  g.solid = m.solid;
  g.hasNormals = m.hasNormals;
  g.hasColors = m.hasColors;
  g.colorsHaveAlpha = m.hasColors && m.colorsHaveAlpha;
  g.hasTexcoords = !m.texcoords.empty();
  g.isGlyphMesh = m.isGlyphMesh;

  // local-frame centroid for the transparency back-to-front sort.
  if (!m.positions.empty()) {
    SFVec3f sum{0.0f, 0.0f, 0.0f};
    for (const SFVec3f &p : m.positions) { sum.x += p.x; sum.y += p.y; sum.z += p.z; }
    const float inv = 1.0f / static_cast<float>(m.positions.size());
    g.localCentroid = SFVec3f{sum.x * inv, sum.y * inv, sum.z * inv};
  }

  // Interleave into one packed vertex stream. Fill missing normal/color streams
  // with defaults so the attribute layout is uniform across every mesh.
  const std::size_t n = m.positions.size();
  std::vector<GpuVertex> verts(n);
  auto volumeSets = authoredVolumeSets(m, g.volumeSets);
  const auto boxCoords = volumeSets.empty() ? ex::texCoords3Of(m) : std::vector<SFVec3f>{};
  if (volumeSets.empty()) volumeSets.push_back(&boxCoords);
  for (std::size_t i = 0; i < n; ++i) {
    verts[i].pos = m.positions[i];
    verts[i].normal = (i < m.normals.size()) ? m.normals[i]
                                             : SFVec3f{0.0f, 1.0f, 0.0f};
    verts[i].color = (m.hasColors && i < m.colors.size())
                         ? m.colors[i]
                         : SFColorRGBA{1.0f, 1.0f, 1.0f, 1.0f};
    // texcoords are parallel to positions when authored (X3D bottom-left =
    // GL convention; no v-flip). Default (0,0) when the mesh has none.
    verts[i].texcoord =
        (i < m.texcoords.size()) ? m.texcoords[i] : SFVec2f{0.0f, 0.0f};
    const std::size_t lastSet = m.texcoordSets.empty() ? 0 : m.texcoordSets.size() - 1;
    for (std::size_t s = 0; s < 7; ++s) {
      const std::size_t index = std::min(s + 1, lastSet);
      const auto *set = index > 0 ? &m.texcoordSets[index] : nullptr;
      verts[i].texcoordSet[s] =
          set && i < set->size() ? (*set)[i] : verts[i].texcoord;
    }
    verts[i].fogDepth = i < m.fogDepths.size() ? m.fogDepths[i] : -1.0f;
    for (std::size_t s = 0; s < volumeSets.size(); ++s)
      if (i < volumeSets[s]->size()) verts[i].volumeCoords[s] = (*volumeSets[s])[i];
  }

  glGenVertexArrays(1, &g.vao);
  glGenBuffers(1, &g.vbo);
  glGenBuffers(1, &g.ebo);
  glBindVertexArray(g.vao);

  glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
  glBufferData(GL_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(verts.size() * sizeof(GpuVertex)),
               verts.data(), GL_STATIC_DRAW);

  glEnableVertexAttribArray(0); // aPos
  glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                        reinterpret_cast<void *>(offsetof(GpuVertex, pos)));
  glEnableVertexAttribArray(1); // aNormal
  glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                        reinterpret_cast<void *>(offsetof(GpuVertex, normal)));
  glEnableVertexAttribArray(2); // aColor (rgba)
  glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                        reinterpret_cast<void *>(offsetof(GpuVertex, color)));
  glEnableVertexAttribArray(3); // aTexCoord
  glVertexAttribPointer(3, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                        reinterpret_cast<void *>(offsetof(GpuVertex, texcoord)));
  for (GLuint s = 0; s < 7; ++s) { // aTexCoord1..7 (§18.4.3 UV sets)
    const GLuint location = s < 3 ? 5 + s : 8 + (s - 3);
    glEnableVertexAttribArray(location);
    glVertexAttribPointer(location, 2, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void *>(offsetof(GpuVertex, texcoordSet) +
                                                   s * sizeof(SFVec2f)));
  }
  glEnableVertexAttribArray(12); // aFogDepth (§24.4.3)
  glVertexAttribPointer(12, 1, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                        reinterpret_cast<void *>(offsetof(GpuVertex, fogDepth)));
  for (GLuint k = 0; k < 3; ++k) { // aVolumeCoords (§33)
    glEnableVertexAttribArray(13 + k);
    glVertexAttribPointer(13 + k, 4, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void *>(offsetof(GpuVertex, volumeCoords) +
                                                   k * 4 * sizeof(float)));
  }

  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER,
               static_cast<GLsizeiptr>(m.indices.size() * sizeof(std::uint32_t)),
               m.indices.data(), GL_STATIC_DRAW);
  g.indexCount = static_cast<GLsizei>(m.indices.size());

  glBindVertexArray(0);
  return g;
}

} // namespace poc::detail
