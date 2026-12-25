#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "GeometryFields.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numeric>
#include <span>
#include <unordered_map>
#include <unordered_set>

namespace x3d::runtime::extract::mesh_detail {

SFColorRGBA promote(const SFColor &c) {
  return SFColorRGBA{c.r, c.g, c.b, 1.0f};
}

SFVec3d triangleAreaVector(const SFVec3f &a, const SFVec3f &b, const SFVec3f &c) {
  const SFVec3d u{double(b.x) - a.x, double(b.y) - a.y, double(b.z) - a.z};
  const SFVec3d v{double(c.x) - a.x, double(c.y) - a.y, double(c.z) - a.z};
  return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}

SFVec3f unitNormal(const SFVec3d &n) {
  // Axis-aligned faces have just one nonzero component. Keep the signs of
  // the two zero components, as division by a positive length would.
  const auto sign = [](double v) { return float(std::copysign(1.0, v)); };
  if (n.x == 0 && n.y == 0 && std::isfinite(n.z)) {
    if (n.z == 0) return {};
    return {float(n.x), float(n.y), sign(n.z)};
  }
  if (n.x == 0 && n.z == 0 && std::isfinite(n.y))
    return {float(n.x), sign(n.y), float(n.z)};
  if (n.y == 0 && n.z == 0 && std::isfinite(n.x))
    return {sign(n.x), float(n.y), float(n.z)};
  const double len = std::hypot(n.x, n.y, n.z);
  if (len == 0)
    return {};
  return {float(n.x / len), float(n.y / len), float(n.z / len)};
}

SFVec3f faceNormal(const SFVec3f &a, const SFVec3f &b, const SFVec3f &c) {
  return unitNormal(triangleAreaVector(a, b, c));
}

// Comparing every pair of triangles at one vertex costs the square of their
// number. The tip of a finely divided cone, or a hostile file, has thousands.
// Past this many, the normals are grouped by direction and compared by group.
constexpr std::size_t kMaxPairwiseIncidents = 1024;

// The smoothed normal of each corner in `own` (the flat normal of its triangle)
// at a vertex shared by the triangles with the normals `flat`. A corner sums
// its group's view: the groups whose mean direction lies within the crease of
// its own group's, so the crease angle holds to within a group's width.
static std::vector<SFVec3f> smoothByDirection(std::span<const SFVec3f> flat,
                                              std::span<const SFVec3f> own, float threshold) {
  constexpr int kCells = 16; // per cube face edge, 8 degrees or less each
  struct Group {
    SFVec3d sum{};
    SFVec3f mean{}, smooth{};
  };
  const auto cellOf = [](const SFVec3f &n) {
    const float a[3] = {std::fabs(n.x), std::fabs(n.y), std::fabs(n.z)};
    const int axis = a[0] >= a[1] && a[0] >= a[2] ? 0 : a[1] >= a[2] ? 1 : 2;
    if (!(a[axis] > 0) || !std::isfinite(a[axis])) return 0u; // no direction
    const float v[3] = {n.x, n.y, n.z};
    const auto cell = [&](float f) {
      return static_cast<unsigned>(std::clamp((f / a[axis] + 1) * 0.5f * kCells, 0.0f, kCells - 1.0f));
    };
    const unsigned face = 2 * axis + (v[axis] < 0);
    return 1 + (face * kCells + cell(v[(axis + 1) % 3])) * kCells + cell(v[(axis + 2) % 3]);
  };
  std::unordered_map<unsigned, std::uint32_t> byCell;
  std::vector<Group> groups;
  const auto groupOf = [&](const SFVec3f &n) {
    const auto [it, added] =
        byCell.try_emplace(cellOf(n), static_cast<std::uint32_t>(groups.size()));
    if (added) groups.push_back({{}, n, {}});
    return it->second;
  };
  for (const auto &n : flat) {
    auto &sum = groups[groupOf(n)].sum;
    sum = {sum.x + n.x, sum.y + n.y, sum.z + n.z};
  }
  std::vector<std::uint32_t> group;
  group.reserve(own.size());
  for (const auto &n : own) group.push_back(groupOf(n));
  const auto unit = [](const SFVec3d &v) {
    const double l = std::hypot(v.x, v.y, v.z);
    return l > 1e-12 ? SFVec3f{float(v.x / l), float(v.y / l), float(v.z / l)} : SFVec3f{};
  };
  for (auto &g : groups)
    if (const auto mean = unit(g.sum); mean != SFVec3f{}) g.mean = mean;
  for (auto &g : groups) {
    SFVec3d total{};
    for (const auto &other : groups)
      if (vec3::dot(g.mean, other.mean) >= threshold)
        total = {total.x + other.sum.x, total.y + other.sum.y, total.z + other.sum.z};
    g.smooth = unit(total);
  }
  std::vector<SFVec3f> out(own.size());
  for (std::size_t i = 0; i < own.size(); ++i) {
    const SFVec3f &smooth = groups[group[i]].smooth;
    out[i] = smooth == SFVec3f{} ? own[i] : smooth;
  }
  return out;
}

// All corners at one coordinate use the same ordered list of incident
// triangles. Keep small lists together so the sums can advance independently
// without reassociating any one corner's additions.
static void smoothCorners(std::vector<SFVec3f> &normals, std::span<const SFVec3f> flat,
                          std::span<const std::uint32_t> corners, float threshold) {
  const auto store = [&](std::uint32_t c, SFVec3f sum) {
    const float len = vec3::length(sum);
    normals[c] = len > 1e-12f ? SFVec3f{sum.x / len, sum.y / len, sum.z / len} : flat[c / 3];
  };
  if (corners.size() > kMaxPairwiseIncidents) {
    std::vector<SFVec3f> normal;
    normal.reserve(corners.size());
    for (auto c : corners) normal.push_back(flat[c / 3]);
    const auto smooth = smoothByDirection(normal, normal, threshold);
    for (std::size_t i = 0; i < corners.size(); ++i) normals[corners[i]] = smooth[i];
    return;
  }
  constexpr std::size_t width = 8;
  // Nonfinite inputs need the literal test: zero times NaN is still NaN.
  const auto finite = [&](std::uint32_t c) {
    const auto &normal = flat[c / 3];
    return std::isfinite(normal.x) && std::isfinite(normal.y) && std::isfinite(normal.z);
  };
  if (corners.size() > width || !std::all_of(corners.begin(), corners.end(), finite)) {
    for (auto c : corners) {
      SFVec3f sum{};
      for (auto other : corners)
        if (vec3::dot(flat[c / 3], flat[other / 3]) >= threshold)
          sum = vec3::add(sum, flat[other / 3]);
      store(c, sum);
    }
    return;
  }
  std::array<float, width> x{}, y{}, z{}, sx{}, sy{}, sz{};
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const auto &normal = flat[corners[i] / 3];
    x[i] = normal.x;
    y[i] = normal.y;
    z[i] = normal.z;
  }
  for (std::size_t j = 0; j < corners.size(); ++j) {
    for (std::size_t i = 0; i < width; ++i) {
      const int include = x[i] * x[j] + y[i] * y[j] + z[i] * z[j] >= threshold;
      sx[i] += include * x[j];
      sy[i] += include * y[j];
      sz[i] += include * z[j];
    }
  }
  for (std::size_t i = 0; i < corners.size(); ++i)
    store(corners[i], {sx[i], sy[i], sz[i]});
}

void creaseSmoothNormals(MeshData &m,
                         const std::vector<std::uint32_t> &sourceId,
                         float creaseAngle,
                         const std::vector<std::uint32_t> *triangleFace) {
  const bool pending = m.hasNormals && m.normals.empty() && !triangleFace;
  const std::size_t n = pending ? m.positions.size() : m.normals.size();
  if (n == 0 || sourceId.size() != n || n % 3 != 0)
    return;
  const std::size_t triCount = n / 3;
  if (triangleFace && triangleFace->size() != triCount)
    triangleFace = nullptr;

  // Allocate the persistent stream before the temporary adjacency buffers
  // so consecutive publications can reuse their scratch space.
  std::vector<SFVec3f> out(pending ? n : 0);

  // Pending triangle lists need only the frozen positions. Other meshes
  // already carry the flat face normal at the first corner of each triangle.
  std::vector<SFVec3f> faceN(triCount);
  for (std::size_t t = 0; t < triCount; ++t) {
    const auto i = t * 3;
    if (pending) {
      const auto flat = faceNormal(m.positions[i], m.positions[i + 1], m.positions[i + 2]);
      faceN[t] = m.ccw ? flat : SFVec3f{-flat.x, -flat.y, -flat.z};
    } else {
      faceN[t] = m.normals[i];
    }
  }

  const float threshold =
      std::cos(std::clamp(creaseAngle, 0.0f, 3.14159265358979323846f)) - 1e-6f;

  // A compact range of incidents per source vertex avoids a hash lookup
  // and separate allocation per vertex.
  // Keep the hash buckets for sparse indices, where a large unused coordinate
  // prefix would otherwise dominate the allocation.
  const std::size_t maxId = *std::max_element(sourceId.begin(), sourceId.end());
  std::vector<std::size_t> offsets;
  std::vector<std::uint32_t> triangles;
  std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> sparse;
  if (maxId < n && maxId < std::numeric_limits<std::size_t>::max() - 1) {
    offsets.resize(maxId + 2);
    for (auto id : sourceId)
      ++offsets[id];
    std::partial_sum(offsets.begin(), offsets.end(), offsets.begin());
    triangles.resize(n);
    // Filling backwards turns bucket ends into starts and preserves order.
    if (!triangleFace && maxId < n / 2 && n <= UINT32_MAX) {
      // With one triangle per face we need no polygon filter. Keep the
      // corner ordinal so each vertex can write its own results in place.
      for (std::size_t c = n; c-- > 0;)
        triangles[--offsets[sourceId[c]]] = static_cast<std::uint32_t>(c);
      auto &normals = pending ? out : m.normals;
      for (std::size_t id = 0; id + 1 < offsets.size(); ++id)
        smoothCorners(normals, faceN,
                      std::span(triangles).subspan(offsets[id], offsets[id + 1] - offsets[id]),
                      threshold);
      if (pending) m.normals.swap(out);
      return;
    }
    for (std::size_t c = n; c-- > 0;)
      triangles[--offsets[sourceId[c]]] = static_cast<std::uint32_t>(c / 3);
  } else {
    sparse.reserve(triCount * 2);
    for (std::size_t c = 0; c < n; ++c)
      sparse[sourceId[c]].push_back(static_cast<std::uint32_t>(c / 3));
  }
  if (triangleFace) {
    std::vector<std::uint32_t> counted;
    std::unordered_set<std::uint32_t> manyCounted;
    // Select the first nonzero triangle normal per polygon at this vertex.
    // Selection is independent of which corner's crease test uses the list.
    const auto keepFaces = [&](std::span<const std::uint32_t> incident,
                               std::uint32_t *dest) {
      counted.clear();
      manyCounted.clear();
      const bool many = incident.size() > 64;
      std::size_t kept = 0;
      for (auto tri : incident) {
        const auto &normal = faceN[tri];
        if (normal.x == 0.0f && normal.y == 0.0f && normal.z == 0.0f)
          continue;
        const auto face = (*triangleFace)[tri];
        if (many) {
          if (!manyCounted.insert(face).second) continue;
        } else {
          if (std::find(counted.begin(), counted.end(), face) != counted.end())
            continue;
          counted.push_back(face);
        }
        *dest++ = tri;
        ++kept;
      }
      return kept;
    };
    if (!offsets.empty()) {
      std::size_t write = 0;
      for (std::size_t id = 0; id + 1 < offsets.size(); ++id) {
        const std::size_t start = offsets[id];
        offsets[id] = write;
        write += keepFaces(std::span(triangles).subspan(start, offsets[id + 1] - start),
                           triangles.data() + write);
      }
      offsets.back() = write;
    } else {
      for (auto &[id, incident] : sparse)
        incident.resize(keepFaces(incident, incident.data()));
    }
  }

  if (!pending) out.resize(n);
  const auto incidents = [&](std::uint32_t id) {
    return offsets.empty()
               ? std::span<const std::uint32_t>(sparse.at(id))
               : std::span<const std::uint32_t>(triangles.data() + offsets[id],
                                                offsets[id + 1] - offsets[id]);
  };
  std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> crowded;
  for (std::size_t c = 0; c < n; ++c) {
    const std::size_t tri = c / 3;
    const SFVec3f &fn = faceN[tri];
    SFVec3f acc{0.0f, 0.0f, 0.0f};
    const auto tris = incidents(sourceId[c]);
    if (tris.size() > kMaxPairwiseIncidents) {
      crowded[sourceId[c]].push_back(static_cast<std::uint32_t>(c));
      continue;
    }
    for (std::uint32_t ot : tris) {
      const SFVec3f &on = faceN[ot];
      // Include incident normals within the corner's crease angle.
      const float d = fn.x * on.x + fn.y * on.y + fn.z * on.z;
      if (d >= threshold) {
        acc.x += on.x;
        acc.y += on.y;
        acc.z += on.z;
      }
    }
    const float len = std::sqrt(acc.x * acc.x + acc.y * acc.y + acc.z * acc.z);
    out[c] = (len > 1e-12f)
                 ? SFVec3f{acc.x / len, acc.y / len, acc.z / len}
                 : fn; // keep the flat normal if nothing accumulated.
  }
  for (const auto &[id, corners] : crowded) {
    std::vector<SFVec3f> flat, own;
    for (auto tri : incidents(id)) flat.push_back(faceN[tri]);
    for (auto c : corners) own.push_back(faceN[c / 3]);
    const auto smooth = smoothByDirection(flat, own, threshold);
    for (std::size_t i = 0; i < corners.size(); ++i) out[corners[i]] = smooth[i];
  }
  m.normals.swap(out);
}

void generateDefaultTexCoords(MeshData &m, std::span<const SFVec3f> points) {
  if (m.positions.empty())
    return;

  SFVec3f lo = m.positions[0], hi = m.positions[0];
  const auto include = [&](const SFVec3f &p) {
    lo.x = std::min(lo.x, p.x);
    hi.x = std::max(hi.x, p.x);
    lo.y = std::min(lo.y, p.y);
    hi.y = std::max(hi.y, p.y);
    lo.z = std::min(lo.z, p.z);
    hi.z = std::max(hi.z, p.z);
  };
  if (!points.empty()) {
    // Only emitted coordinates contribute. Keep first-use order for ties
    // (including signed zeros), and stop once all points have been used.
    std::vector<bool> seen(points.size());
    std::size_t remaining = points.size();
    for (auto index : m.sourceCoordIndex) {
      if (seen[index]) continue;
      seen[index] = true;
      include(points[index]);
      if (--remaining == 0) break;
    }
  } else {
    for (const auto &p : m.positions) include(p);
  }
  const float size[3] = {hi.x - lo.x, hi.y - lo.y, hi.z - lo.z};
  const float mn[3] = {lo.x, lo.y, lo.z};

  // Sdim = largest dimension, Tdim = second-largest. Tie-break preferring
  // X(0) then Y(1) then Z(2): a strict '>' comparison walking 0,1,2 keeps the
  // earlier axis on a tie.
  int sDim = 0;
  for (int a = 1; a < 3; ++a)
    if (size[a] > size[sDim])
      sDim = a;
  int tDim = -1;
  for (int a = 0; a < 3; ++a) {
    if (a == sDim)
      continue;
    if (tDim < 0 || size[a] > size[tDim])
      tDim = a;
  }

  const float sSize = size[sDim];
  const float invS = (sSize > 0.0f) ? 1.0f / sSize : 0.0f;

  m.texcoords.clear();
  m.texcoords.reserve(m.positions.size());
  // The primary coordinates are also UV set zero. Write both streams
  // while the projected value is in hand.
  auto &first = m.texcoordSets.size() == 1 && m.texcoordSets.front().empty()
      ? m.texcoordSets.front() : m.texcoordSets.emplace_back();
  first.reserve(m.positions.size());
  // Select the two components once for the whole stream.
  constexpr float SFVec3f::*axis[] = {&SFVec3f::x, &SFVec3f::y, &SFVec3f::z};
  const auto s = axis[sDim], t = axis[tDim];
  const auto project = [&](const SFVec3f &p) {
    return SFVec2f{(p.*s - mn[sDim]) * invS, (p.*t - mn[tDim]) * invS};
  };
  const auto append = [&](SFVec2f uv) {
    m.texcoords.push_back(uv);
    first.push_back(uv);
  };
  if (!points.empty()) {
    std::vector<SFVec2f> projected;
    projected.reserve(points.size());
    for (const auto &p : points) projected.push_back(project(p));
    for (auto index : m.sourceCoordIndex) append(projected[index]);
  } else {
    for (const auto &p : m.positions) append(project(p));
  }
}

void generateDefaultTexCoords(MeshData &m) {
  generateDefaultTexCoords(m, {});
}

// §18.4.4: MultiTextureCoordinate.texCoord holds single texture coordinate
// nodes. A nested MultiTextureCoordinate (possibly a DEF/USE cycle) is not one,
// so it is skipped rather than recursed into.
static bool isMultiTexCoord(const X3DNode *n) {
  return n && n->nodeTypeName() == "MultiTextureCoordinate";
}

std::vector<SFVec2f> texturePoints2D(const X3DNode &tc) {
  using namespace ::x3d::runtime::geombounds;
  const std::string type = tc.nodeTypeName();
  if (type == "MultiTextureCoordinate") {
    const auto children = getField<MFNode>(tc, "texCoord", {});
    for (const auto &child : children) {
      if (!child || isMultiTexCoord(child.get()))
        continue;
      auto points = texturePoints2D(*child);
      if (!points.empty())
        return points;
    }
    return {};
  }
  if (type == "TextureCoordinate3D") {
    std::vector<SFVec2f> out;
    auto points = getField<std::vector<SFVec3f>>(tc, "point", {});
    out.reserve(points.size());
    for (const auto &p : points)
      out.push_back(SFVec2f{p.x, p.y});
    return out;
  }
  if (type == "TextureCoordinate4D") {
    std::vector<SFVec2f> out;
    auto points = getField<std::vector<SFVec4f>>(tc, "point", {});
    out.reserve(points.size());
    for (const auto &p : points) {
      const float invW = (p.w != 0.0f) ? (1.0f / p.w) : 1.0f;
      out.push_back(SFVec2f{p.x * invW, p.y * invW});
    }
    return out;
  }
  return getField<std::vector<SFVec2f>>(tc, "point", {});
}

// The 3D points of a TextureCoordinate3D / TextureCoordinate4D (divided by w),
// or of the MultiTextureCoordinate child texturePoints2D would pick; empty for
// 2D texture coordinates.
std::vector<SFVec3f> texturePoints3D(const X3DNode &tc) {
  using namespace ::x3d::runtime::geombounds;
  const std::string type = tc.nodeTypeName();
  if (type == "MultiTextureCoordinate") {
    for (const auto &child : getField<MFNode>(tc, "texCoord", {})) {
      if (!child || isMultiTexCoord(child.get()) || texturePoints2D(*child).empty()) continue;
      return texturePoints3D(*child);
    }
    return {};
  }
  if (type == "TextureCoordinate3D")
    return getField<std::vector<SFVec3f>>(tc, "point", {});
  if (type == "TextureCoordinate4D") {
    std::vector<SFVec3f> out;
    for (const auto &p : getField<std::vector<SFVec4f>>(tc, "point", {})) {
      const float invW = (p.w != 0.0f) ? (1.0f / p.w) : 1.0f;
      out.push_back(SFVec3f{p.x * invW, p.y * invW, p.z * invW});
    }
    return out;
  }
  return {};
}

// What texturePoints2D divides each point by; empty unless it reads a
// TextureCoordinate4D. A component of 0 names no point and is read as 1.
std::vector<float> texturePointWeights(const X3DNode &tc) {
  using namespace ::x3d::runtime::geombounds;
  const std::string type = tc.nodeTypeName();
  if (type == "MultiTextureCoordinate") {
    for (const auto &child : getField<MFNode>(tc, "texCoord", {}))
      if (child && !isMultiTexCoord(child.get()) && !texturePoints2D(*child).empty())
        return texturePointWeights(*child);
    return {};
  }
  std::vector<float> out;
  if (type == "TextureCoordinate4D")
    for (const auto &p : getField<std::vector<SFVec4f>>(tc, "point", {}))
      out.push_back(p.w != 0.0f ? p.w : 1.0f);
  return out;
}

std::vector<std::vector<SFVec2f>> texturePointSets2D(const X3DNode &tc) {
  using namespace ::x3d::runtime::geombounds;
  if (tc.nodeTypeName() != "MultiTextureCoordinate")
    return {texturePoints2D(tc)};
  std::vector<std::vector<SFVec2f>> out;
  const auto children = getField<MFNode>(tc, "texCoord", {});
  const auto used = std::min(children.size(), kMaxTextureCoordinateSets);
  out.reserve(used);
  for (const auto &child : std::span(children).first(used))
    out.push_back(child && !isMultiTexCoord(child.get()) ? texturePoints2D(*child)
                                                         : std::vector<SFVec2f>{});
  return out;
}

AttrResolvers buildAttrs(const X3DNode &geom) {
  using namespace ::x3d::runtime::geombounds;
  AttrResolvers a;

  if (auto nrm = getNode(geom, "normal")) {
    a.normals = getField<std::vector<SFVec3f>>(*nrm, "vector", {});
    a.hasNormal = !a.normals.empty();
  }
  if (auto tan = getNode(geom, "tangent")) {
    a.tangents = getField<std::vector<SFVec4f>>(*tan, "vector", {});
    a.hasTangent = !a.tangents.empty();
  }

  // Color OR ColorRGBA via the single "color" slot; ColorRGBA carried as-is,
  // SFColor promoted to alpha=1.
  if (auto col = getNode(geom, "color")) {
    const std::string ct = col->nodeTypeName();
    if (ct == "ColorRGBA") {
      a.colors = getField<std::vector<SFColorRGBA>>(*col, "color", {});
    } else { // "Color" (or any color-bearing node) -> promote MFColor.
      auto rgb = getField<std::vector<SFColor>>(*col, "color", {});
      a.colors.reserve(rgb.size());
      for (const auto &c : rgb)
        a.colors.push_back(promote(c));
    }
    a.hasColor = !a.colors.empty();
  }

  if (auto tc = getNode(geom, "texCoord")) {
    a.texcoordSets = texturePointSets2D(*tc);
    for (const auto &set : a.texcoordSets) {
      if (!set.empty()) {
        a.texcoords = set;
        break;
      }
    }
    a.hasTexCoord = !a.texcoords.empty();
    a.texcoords3 = texturePoints3D(*tc);
    a.texcoordWeights = texturePointWeights(*tc);
    if (a.texcoordSets.size() > 1) {
      const auto children = getField<MFNode>(*tc, "texCoord", {});
      for (const auto &child : std::span(children).first(a.texcoordSets.size()))
        a.texcoordSets3.push_back(
            child && !isMultiTexCoord(child.get()) ? texturePoints3D(*child)
                                                  : std::vector<SFVec3f>{});
      if (std::all_of(a.texcoordSets3.begin(), a.texcoordSets3.end(),
                      [](const auto &set) { return set.empty(); }))
        a.texcoordSets3.clear();
      for (const auto &child : std::span(children).first(a.texcoordSets.size()))
        a.texcoordSetWeights.push_back(
            child && !isMultiTexCoord(child.get()) ? texturePointWeights(*child)
                                                  : std::vector<float>{});
    } else {
      a.texcoordSetWeights = {a.texcoordWeights};
    }
  }

  a.normalIndex = getField<std::vector<int>>(geom, "normalIndex", {});
  a.colorIndex = getField<std::vector<int>>(geom, "colorIndex", {});
  a.texCoordIndex = getField<std::vector<int>>(geom, "texCoordIndex", {});

  a.normalPerVertex = getField<SFBool>(geom, "normalPerVertex", true);
  a.colorPerVertex = getField<SFBool>(geom, "colorPerVertex", true);
  return a;
}

// A weight that is the same at the corners of every face does not change the
// interpolated coordinate, which is the usual case.
void dropEqualTexcoordWeights(MeshData &m) {
  const auto prune = [&](std::vector<float> &weights) {
    bool varies = false;
    if (weights.size() == m.positions.size())
      for (std::size_t i = 0; i + 2 < m.indices.size() && !varies; i += 3)
        varies = weights[m.indices[i]] != weights[m.indices[i + 1]] ||
                 weights[m.indices[i]] != weights[m.indices[i + 2]];
    if (!varies) weights.clear();
  };
  prune(m.texcoordWeights);
  std::ranges::for_each(m.texcoordSetWeights, prune);
  if (std::ranges::all_of(m.texcoordSetWeights, [](const auto &set) { return set.empty(); }))
    m.texcoordSetWeights.clear();
}

// Both lattice emitters expand each triangle into three parallel corners.
void reserveLatticeCorners(MeshData &m, std::size_t count) {
  m.positions.reserve(m.positions.size() + count);
  m.normals.reserve(m.normals.size() + count);
  m.indices.reserve(m.indices.size() + count);
  m.latticeIndex.reserve(m.latticeIndex.size() + count);
}

} // namespace x3d::runtime::extract::mesh_detail
