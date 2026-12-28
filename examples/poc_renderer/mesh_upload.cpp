#include "detail/RendererDetail.hpp"

#include "../LinePattern.hpp"
#include "HAnimSkin.hpp"
#include "RenderPlacement.hpp"
#include "Texture3D.hpp"
#include "draw_math.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <type_traits>
#include <vector>

namespace poc::detail {

using namespace x3d::core;

namespace {

// Missing vertex streams use defaults to keep a uniform attribute layout.
struct GpuVertex {
  SFVec3f pos;
  SFVec3f normal;
  SFColorRGBA color;
  // (s, t, 1) times the weight of the UV set (MeshData::texcoordWeights), which
  // is 1 in most meshes. X3D texture origin is bottom-left, matching GL; no flip.
  SFVec3f texcoord;
  // §18.4.3 MultiTexture: UV sets 1..7 (aTexCoord1..7); a missing set repeats
  // the last authored set, so a channel beyond them samples that set, as
  // cpu_raster clamps it.
  SFVec3f texcoordSet[7];
  float fogDepth; // §24.4.3 FogCoordinate depth (aFogDepth); -1 = none.
  // §33 3D texture coordinates (aVolumeCoords): GpuMesh::volumeSets, or the
  // §33.2.4 bounding-box default first (Texture3D.hpp texCoords3Of), times the
  // weight of the UV set that names them.
  SFVec3f volumeCoords[kMaxVolumeSets];
};

static_assert(std::is_trivially_copyable_v<GpuVertex> && sizeof(GpuVertex) % sizeof(float) == 0);

// Every member of a GpuVertex is made of floats.
GpuVertex mix(const GpuVertex &a, const GpuVertex &b, float t) {
  using Floats = std::array<float, sizeof(GpuVertex) / sizeof(float)>;
  Floats x = std::bit_cast<Floats>(a);
  const Floats y = std::bit_cast<Floats>(b);
  for (std::size_t i = 0; i < x.size(); ++i) x[i] += (y[i] - x[i]) * t;
  return std::bit_cast<GpuVertex>(x);
}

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

void destroyMesh(GpuMesh &g) {
  for (auto &basis : g.normalBases) {
    glDeleteTextures(1, &basis.texture);
    glDeleteBuffers(1, &basis.buffer);
  }
  g.normalBases.clear();
  glDeleteVertexArrays(1, &g.vao);
  glDeleteBuffers(1, &g.vbo);
  glDeleteBuffers(1, &g.ebo);
}

void destroySkin(GpuSkin &s) {
  glDeleteTextures(1, &s.influences);
  glDeleteTextures(1, &s.palette);
  glDeleteBuffers(1, &s.ranges);
  glDeleteBuffers(1, &s.influenceBuffer);
  glDeleteBuffers(1, &s.paletteBuffer);
  destroyMesh(s.mesh);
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

namespace {

std::vector<GpuVertex> packVertices(const ex::MeshData &m);
GpuMesh uploadVertices(const ex::MeshData &m, const std::vector<GpuVertex> &verts,
                       const std::vector<std::uint32_t> &indices);

} // namespace

GpuMesh uploadMesh(const ex::MeshData &m) {
  return uploadVertices(m, packVertices(m), m.indices);
}

GpuMesh uploadDashes(const ex::MeshData &m, int linetype, float width,
                     const x3d::runtime::Mat4 &clip, const ex::ViewportRegion &region) {
  const auto runs = x3d::examples::linePattern(linetype);
  const std::vector<GpuVertex> verts = packVertices(m);
  std::vector<SFVec4f> placed;
  placed.reserve(verts.size());
  for (const GpuVertex &v : verts) {
    const auto row = [&, &c = clip.m](int r) {
      return c[r] * v.pos.x + c[4 + r] * v.pos.y + c[8 + r] * v.pos.z + c[12 + r];
    };
    placed.push_back(SFVec4f{row(0), row(1), row(2), row(3)});
  }

  std::vector<GpuVertex> dashes;
  std::size_t run = 0;                  // of the pattern
  double left = 0;                      // pixels to the run's end
  const double unit = std::max(1.0f, width);
  for (std::size_t i = 0; i + 1 < m.indices.size(); i += 2) {
    // A segment that starts where the last one ended carries the pattern on.
    if (i == 0 || m.indices[i] != m.indices[i - 1]) {
      run = 0;
      left = runs[0] * unit;
    }
    const std::uint32_t ia = m.indices[i], ib = m.indices[i + 1];
    const SFVec4f a = placed[ia], b = placed[ib];
    double enter = 0, leave = 1;
    const auto cut = [&](double da, double db) {
      if (da < 0 && db < 0) leave = -1;
      else if (da < 0) enter = std::max(enter, da / (da - db));
      else if (db < 0) leave = std::min(leave, da / (da - db));
    };
    for (const auto &axis : {&SFVec4f::x, &SFVec4f::y, &SFVec4f::z}) {
      cut(double{a.w} - a.*axis, double{b.w} - b.*axis);
      cut(double{a.w} + a.*axis, double{b.w} + b.*axis);
    }
    const auto at = [&](double t) {
      return std::array{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.w + (b.w - a.w) * t};
    };
    const auto start = at(enter), end = at(leave);
    if (enter > leave || !(start[2] > 0 && end[2] > 0)) continue;
    const double length = std::hypot((end[0] / end[2] - start[0] / start[2]) * region.width / 2,
                                     (end[1] / end[2] - start[1] / start[2]) * region.height / 2);
    // The mesh's own parameter where the line is `pixels` past `start`: the
    // picture divides by w, the mesh does not.
    const auto parameter = [&](double pixels) {
      const double t = length > 0 ? pixels / length : 1;
      return static_cast<float>(enter + (leave - enter) * t * start[2] / (end[2] + t * (start[2] - end[2])));
    };
    for (double from = 0; from < length;) {
      const double to = std::min(length, from + left);
      if (run % 2 == 0) {
        dashes.push_back(mix(verts[ia], verts[ib], parameter(from)));
        dashes.push_back(mix(verts[ia], verts[ib], parameter(to)));
      }
      left -= to - from;
      from = to;
      if (left <= 1e-6) {
        run = (run + 1) % runs.size();
        left = runs[run] * unit;
      }
    }
  }
  std::vector<std::uint32_t> indices(dashes.size());
  std::iota(indices.begin(), indices.end(), 0u);
  return uploadVertices(m, dashes, indices);
}

namespace {

GpuMesh uploadVertices(const ex::MeshData &m, const std::vector<GpuVertex> &verts,
                       const std::vector<std::uint32_t> &indices) {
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

  authoredVolumeSets(m, g.volumeSets);
  g.weightedUv = !m.texcoordWeights.empty() ||
                 std::ranges::any_of(m.texcoordSetWeights, [](const auto &set) { return !set.empty(); });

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
  glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                        reinterpret_cast<void *>(offsetof(GpuVertex, texcoord)));
  for (GLuint s = 0; s < 7; ++s) { // aTexCoord1..7 (§18.4.3 UV sets)
    const GLuint location = s < 3 ? 5 + s : 8 + (s - 3);
    glEnableVertexAttribArray(location);
    glVertexAttribPointer(location, 3, GL_FLOAT, GL_FALSE, sizeof(GpuVertex),
                          reinterpret_cast<void *>(offsetof(GpuVertex, texcoordSet) +
                                                   s * sizeof(SFVec3f)));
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
               static_cast<GLsizeiptr>(indices.size() * sizeof(std::uint32_t)),
               indices.data(), GL_STATIC_DRAW);
  g.indexCount = static_cast<GLsizei>(indices.size());

  glBindVertexArray(0);
  return g;
}

std::vector<GpuVertex> packVertices(const ex::MeshData &m) {
  // Interleave into one packed vertex stream. Fill missing normal/color streams
  // with defaults so the attribute layout is uniform across every mesh.
  const std::size_t n = m.positions.size();
  std::vector<GpuVertex> verts(n);
  std::array<int, kMaxUvSets> ofUvSet;
  auto volumeSets = authoredVolumeSets(m, ofUvSet);
  const auto boxCoords = volumeSets.empty() ? ex::texCoords3Of(m) : std::vector<SFVec3f>{};
  if (volumeSets.empty()) volumeSets.push_back(&boxCoords);
  const std::size_t lastSet = m.texcoordSets.empty() ? 0 : m.texcoordSets.size() - 1;
  const auto weightOf = [&](std::size_t set, std::size_t i) {
    set = std::min(set, lastSet);
    const auto &weights =
        set < m.texcoordSetWeights.size() ? m.texcoordSetWeights[set] : m.texcoordWeights;
    return i < weights.size() ? weights[i] : 1.0f;
  };
  const auto weighted = [](const SFVec2f &uv, float q) { return SFVec3f{uv.x * q, uv.y * q, q}; };
  for (std::size_t i = 0; i < n; ++i) {
    verts[i].pos = m.positions[i];
    verts[i].normal = (i < m.normals.size()) ? m.normals[i]
                                             : SFVec3f{0.0f, 1.0f, 0.0f};
    verts[i].color = (m.hasColors && i < m.colors.size())
                         ? m.colors[i]
                         : SFColorRGBA{1.0f, 1.0f, 1.0f, 1.0f};
    // texcoords are parallel to positions when authored (X3D bottom-left =
    // GL convention; no v-flip). Default (0,0) when the mesh has none.
    const SFVec2f primary =
        (i < m.texcoords.size()) ? m.texcoords[i] : SFVec2f{0.0f, 0.0f};
    verts[i].texcoord = weighted(primary, weightOf(0, i));
    for (std::size_t s = 0; s < 7; ++s) {
      const std::size_t index = std::min(s + 1, lastSet);
      const auto *set = index > 0 ? &m.texcoordSets[index] : nullptr;
      verts[i].texcoordSet[s] =
          weighted(set && i < set->size() ? (*set)[i] : primary, weightOf(index, i));
    }
    verts[i].fogDepth = i < m.fogDepths.size() ? m.fogDepths[i] : -1.0f;
    for (std::size_t s = 0; s < volumeSets.size(); ++s) {
      if (i >= volumeSets[s]->size()) continue;
      const auto uvSet = std::ranges::find(ofUvSet, static_cast<int>(s)) - ofUvSet.begin();
      const SFVec3f &str = (*volumeSets[s])[i];
      const float q = weightOf(static_cast<std::size_t>(uvSet), i);
      verts[i].volumeCoords[s] = SFVec3f{str.x * q, str.y * q, str.z * q};
    }
  }
  return verts;
}

} // namespace

} // namespace poc::detail
