#include "MeshBuilder.hpp"
#include "HAnimSkin.hpp"

#include "ConstrainedTriangulation.hpp"
#include "FieldRead.hpp"
#include "GeometryBounds.hpp"
#include "NurbsEval.hpp"
#include "TextExtract.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/ContourPolyline2D.hpp"
#include "x3d/nodes/ElevationGrid.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <map>
#include <numeric>
#include <optional>
#include <span>
#include <unordered_map>

namespace x3d::runtime::extract::mesh_detail {

SFColorRGBA promote(const SFColor &c) {
  return SFColorRGBA{c.r, c.g, c.b, 1.0f};
}

static SFVec3d triangleAreaVector(const SFVec3f &a, const SFVec3f &b,
                                  const SFVec3f &c) {
  const SFVec3d u{double(b.x) - a.x, double(b.y) - a.y, double(b.z) - a.z};
  const SFVec3d v{double(c.x) - a.x, double(c.y) - a.y, double(c.z) - a.z};
  return {u.y * v.z - u.z * v.y, u.z * v.x - u.x * v.z, u.x * v.y - u.y * v.x};
}

static SFVec3f unitNormal(const SFVec3d &n) {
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

std::vector<std::array<int, 3>>
earClipPolygon(const std::vector<SFVec3f> &poly) {
  std::vector<std::array<int, 3>> tris;
  const int n = static_cast<int>(poly.size());
  if (n < 3)
    return tris;

  // Newell normal of the ring (robust for non-planar / concave polygons).
  SFVec3f nrm{0, 0, 0};
  for (int i = 0; i < n; ++i) {
    const SFVec3f &a = poly[i];
    const SFVec3f &b = poly[(i + 1) % n];
    nrm.x += (a.y - b.y) * (a.z + b.z);
    nrm.y += (a.z - b.z) * (a.x + b.x);
    nrm.z += (a.x - b.x) * (a.y + b.y);
  }
  const float nl = std::sqrt(nrm.x * nrm.x + nrm.y * nrm.y + nrm.z * nrm.z);
  if (nl <= 0.0f)
    return tris; // fully degenerate ring.
  nrm = SFVec3f{nrm.x / nl, nrm.y / nl, nrm.z / nl};

  // Build an in-plane orthonormal basis (u,v) so v = nrm x u; a (u,v)
  // coordinate pair preserves the polygon's CCW orientation about nrm.
  SFVec3f ref = (std::fabs(nrm.x) < 0.9f) ? SFVec3f{1, 0, 0} : SFVec3f{0, 1, 0};
  SFVec3f u{ref.y * nrm.z - ref.z * nrm.y, ref.z * nrm.x - ref.x * nrm.z,
            ref.x * nrm.y - ref.y * nrm.x};
  const float ul = std::sqrt(u.x * u.x + u.y * u.y + u.z * u.z);
  u = SFVec3f{u.x / ul, u.y / ul, u.z / ul};
  SFVec3f v{nrm.y * u.z - nrm.z * u.y, nrm.z * u.x - nrm.x * u.z,
            nrm.x * u.y - nrm.y * u.x};

  // Project in double: a vertex on an ear's edge must not drift outside it.
  struct P2 {
    double x, y;
  };
  std::vector<P2> pp(n);
  double minX = 0, maxX = 0, minY = 0, maxY = 0;
  for (int i = 0; i < n; ++i) {
    const SFVec3f &q = poly[i];
    pp[i] = P2{double(q.x) * u.x + double(q.y) * u.y + double(q.z) * u.z,
               double(q.x) * v.x + double(q.y) * v.y + double(q.z) * v.z};
    minX = i ? std::min(minX, pp[i].x) : pp[i].x;
    maxX = i ? std::max(maxX, pp[i].x) : pp[i].x;
    minY = i ? std::min(minY, pp[i].y) : pp[i].y;
    maxY = i ? std::max(maxY, pp[i].y) : pp[i].y;
  }
  // Containment tolerance, as a distance from an ear's edge: float input puts
  // a vertex that lies on the edge a few ulps to either side of it.
  const double tol = 1e-6 * std::max(maxX - minX, maxY - minY);

  auto crossZ = [](const P2 &a, const P2 &b, const P2 &c) {
    return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  };
  // Point in or on the CCW triangle abc, within tol of its edges.
  auto onLeft = [&](const P2 &a, const P2 &b, const P2 &p) {
    return crossZ(a, b, p) >= -tol * std::hypot(b.x - a.x, b.y - a.y);
  };
  auto inTri = [&](const P2 &p, const P2 &a, const P2 &b, const P2 &c) {
    return onLeft(a, b, p) && onLeft(b, c, p) && onLeft(c, a, p);
  };

  std::vector<int> rem(n);
  for (int i = 0; i < n; ++i)
    rem[i] = i;

  // Ear clipping is O(n^2)..O(n^3) in the ring size, and the ring comes from
  // untrusted coordIndex/crossSection data. Spend at most kEarClipWork corner
  // and containment tests per polygon; past that, fan the remaining ring.
  constexpr std::size_t kEarClipWork = std::size_t{1} << 22;
  std::size_t work = 0;
  int guard = 0;
  while (static_cast<int>(rem.size()) > 3 && guard++ < 4 * n) {
    bool clipped = false;
    const int m = static_cast<int>(rem.size());
    if (work > kEarClipWork) {
      for (int k = 1; k + 1 < m; ++k)
        tris.push_back({rem[0], rem[k], rem[k + 1]});
      return tris;
    }
    for (int i = 0; i < m; ++i) {
      work += static_cast<std::size_t>(m);
      const int ia = rem[(i + m - 1) % m], ib = rem[i], ic = rem[(i + 1) % m];
      const P2 &a = pp[ia], &b = pp[ib], &c = pp[ic];
      // Convex corner w.r.t. CCW orientation (cross >= 0). Skip reflex.
      if (crossZ(a, b, c) <= 0.0)
        continue;
      // No other remaining vertex may lie inside the candidate ear.
      bool ear = true;
      for (int j = 0; j < m; ++j) {
        const int vj = rem[j];
        if (vj == ia || vj == ib || vj == ic)
          continue;
        if (inTri(pp[vj], a, b, c)) {
          ear = false;
          break;
        }
      }
      if (!ear)
        continue;
      tris.push_back({ia, ib, ic});
      rem.erase(rem.begin() + i);
      clipped = true;
      break;
    }
    if (!clipped)
      break; // numerically stuck — bail with what we have.
  }
  if (rem.size() == 3)
    tris.push_back({rem[0], rem[1], rem[2]});
  return tris;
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

static SFVec3f flatNormal(const MeshData &mesh, SFVec3f n) {
  // ccw=FALSE reverses generated normals without changing the authored winding.
  return mesh.ccw ? n : SFVec3f{-n.x, -n.y, -n.z};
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
    faceN[t] = pending
        ? flatNormal(m, faceNormal(m.positions[i], m.positions[i + 1], m.positions[i + 2]))
        : m.normals[i];
  }

  const float threshold =
      std::cos(std::clamp(creaseAngle, 0.0f, 3.14159265358979323846f)) - 1e-6f;

  // A compact range of incidents per source vertex avoids a hash lookup
  // and separate allocation per vertex.
  // Keep the hash buckets for sparse indices, where a large unused coordinate
  // prefix would otherwise dominate the allocation.
  const auto maxId = *std::max_element(sourceId.begin(), sourceId.end());
  std::vector<std::size_t> offsets;
  std::vector<std::uint32_t> triangles;
  std::unordered_map<std::uint32_t, std::vector<std::uint32_t>> sparse;
  if (maxId < n && maxId < std::numeric_limits<std::size_t>::max() - 1) {
    offsets.resize(static_cast<std::size_t>(maxId) + 2);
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
    // Select the first nonzero triangle normal per polygon at this vertex.
    // Selection is independent of which corner's crease test uses the list.
    const auto keepFaces = [&](std::span<const std::uint32_t> incident,
                               std::uint32_t *dest) {
      counted.clear();
      for (auto tri : incident) {
        const auto &normal = faceN[tri];
        if (normal.x == 0.0f && normal.y == 0.0f && normal.z == 0.0f)
          continue;
        const auto face = (*triangleFace)[tri];
        if (std::find(counted.begin(), counted.end(), face) != counted.end())
          continue;
        counted.push_back(face);
        *dest++ = tri;
      }
      return counted.size();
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
  for (std::size_t c = 0; c < n; ++c) {
    const std::size_t tri = c / 3;
    const SFVec3f &fn = faceN[tri];
    SFVec3f acc{0.0f, 0.0f, 0.0f};
    const std::size_t id = sourceId[c];
    const auto tris = offsets.empty()
                          ? std::span<const std::uint32_t>(sparse.at(sourceId[c]))
                          : std::span<const std::uint32_t>(triangles.data() + offsets[id],
                                                           offsets[id + 1] - offsets[id]);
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
  m.normals.swap(out);
}

void smoothHeightGrid(MeshData &m, int xDim, int zDim, float creaseAngle,
                      bool reverseWinding) {
  const std::size_t stride = static_cast<std::size_t>(xDim - 1) * 6;
  if (m.normals.size() != stride * (zDim - 1)) {
    // A grid appended to an existing mesh can share its lattice indices.
    creaseSmoothNormals(m, m.latticeIndex, creaseAngle);
    return;
  }
  const float threshold = std::cos(std::min(creaseAngle, 3.14159265358979323846f)) - 1e-6f;
  const int second = reverseWinding ? 2 : 1;
  const int third = reverseWinding ? 1 : 2;
  for (int j = 0; j < zDim; ++j) {
    for (int i = 0; i < xDim; ++i) {
      // Incident corners in triangle emission order. In the four cells
      // around (i,j) this vertex is respectively v11, v01, v10 and v00.
      const std::size_t cell = j * stride + static_cast<std::size_t>(i) * 6;
      std::array<std::size_t, 6> corners;
      int count = 0;
      if (j > 0 && i > 0) {
        corners[count++] = cell - stride - 6 + second;
        corners[count++] = cell - stride - 6 + 3 + third;
      }
      if (j > 0 && i + 1 < xDim)
        corners[count++] = cell - stride + 3 + second;
      if (j + 1 < zDim && i > 0)
        corners[count++] = cell - 6 + third;
      if (j + 1 < zDim && i + 1 < xDim) {
        corners[count++] = cell;
        corners[count++] = cell + 3;
      }

      // Each expanded corner belongs to just this vertex. Keep its original
      // normal for the crease tests, then write the results in place.
      std::array<SFVec3f, 6> flat;
      for (int k = 0; k < count; ++k)
        flat[k] = m.normals[corners[k]];
      for (int k = 0; k < count; ++k) {
        SFVec3f sum{};
        for (int n = 0; n < count; ++n)
          if (vec3::dot(flat[k], flat[n]) >= threshold)
            sum = vec3::add(sum, flat[n]);
        const float len = vec3::length(sum);
        if (len > 1e-12f)
          m.normals[corners[k]] = {sum.x / len, sum.y / len, sum.z / len};
      }
    }
  }
}

static void generateDefaultTexCoords(MeshData &m, std::span<const SFVec3f> points) {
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

void generateGridTexCoords(MeshData &m, int xDim, int zDim) {
  if (m.positions.empty() || m.latticeIndex.size() != m.positions.size())
    return;
  const float invX = (xDim > 1) ? 1.0f / static_cast<float>(xDim - 1) : 0.0f;
  const float invZ = (zDim > 1) ? 1.0f / static_cast<float>(zDim - 1) : 0.0f;
  m.texcoords.clear();
  m.texcoords.reserve(m.positions.size());
  for (std::uint32_t lid : m.latticeIndex) {
    const int i = (xDim > 0) ? static_cast<int>(lid) % xDim : 0;
    const int j = (xDim > 0) ? static_cast<int>(lid) / xDim : 0;
    m.texcoords.push_back(
        SFVec2f{static_cast<float>(i) * invX, static_cast<float>(j) * invZ});
  }
}

// Authored points per lattice vertex (lid = j*xDim+i).
template <class Coord>
std::vector<Coord> gridTextureSet(const MeshData &mesh,
                                  const std::vector<Coord> &points) {
  if (points.empty() || mesh.latticeIndex.size() != mesh.positions.size())
    return {};
  std::vector<Coord> result;
  result.reserve(mesh.positions.size());
  for (std::uint32_t lid : mesh.latticeIndex)
    result.push_back(lid < points.size() ? points[lid] : Coord{});
  return result;
}

bool resolveGridTexCoords(MeshData &m, const std::vector<SFVec2f> &point) {
  auto coords = gridTextureSet(m, point);
  if (coords.empty()) return false;
  m.texcoords = std::move(coords);
  return true;
}

static void resolveGridTextureSets(MeshData &mesh, const AttrResolvers &attrs,
                                   int xd, int zd) {
  if (!resolveGridTexCoords(mesh, attrs.texcoords))
    generateGridTexCoords(mesh, xd, zd);
  mesh.texcoords3 = gridTextureSet(mesh, attrs.texcoords3);
  if (attrs.texcoordSets.size() > 1) {
    for (const auto &set : attrs.texcoordSets)
      mesh.texcoordSets.push_back(set.empty() ? mesh.texcoords
                                             : gridTextureSet(mesh, set));
  }
  for (const auto &set : attrs.texcoordSets3)
    mesh.texcoordSets3.push_back(gridTextureSet(mesh, set));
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

std::vector<std::vector<SFVec2f>> texturePointSets2D(const X3DNode &tc) {
  using namespace ::x3d::runtime::geombounds;
  if (tc.nodeTypeName() != "MultiTextureCoordinate")
    return {texturePoints2D(tc)};
  std::vector<std::vector<SFVec2f>> out;
  const auto children = getField<MFNode>(tc, "texCoord", {});
  out.reserve(children.size());
  for (const auto &child : children)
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
    if (a.texcoordSets.size() > 1) {
      for (const auto &child : getField<MFNode>(*tc, "texCoord", {}))
        a.texcoordSets3.push_back(
            child && !isMultiTexCoord(child.get()) ? texturePoints3D(*child)
                                                  : std::vector<SFVec3f>{});
      if (std::all_of(a.texcoordSets3.begin(), a.texcoordSets3.end(),
                      [](const auto &set) { return set.empty(); }))
        a.texcoordSets3.clear();
    }
  }

  // §31.4.2 attrib values are per coordinate vertex; coordIndex therefore
  // selects the same source value for every expanded corner.
  for (const auto &node : getField<MFNode>(geom, "attrib", {})) {
    if (!node) continue;
    const std::string type = node->nodeTypeName();
    MeshData::VertexAttribute attr;
    attr.name = getField<SFString>(*node, "name", {});
    std::vector<float> values;
    if (type == "FloatVertexAttribute") {
      const int components = getField<SFInt32>(*node, "numComponents", 4);
      if (components < 1 || components > 4) continue;
      attr.components = static_cast<std::uint32_t>(components);
      values = getField<std::vector<float>>(*node, "value", {});
    } else if (type == "Matrix3VertexAttribute") {
      attr.components = 9;
      for (const auto &m : getField<MFMatrix3f>(*node, "value", {}))
        for (const auto &row : m.matrix) values.insert(values.end(), row, row + 3);
    } else if (type == "Matrix4VertexAttribute") {
      attr.components = 16;
      for (const auto &m : getField<MFMatrix4f>(*node, "value", {}))
        for (const auto &row : m.matrix) values.insert(values.end(), row, row + 4);
    } else continue;
    a.vertexAttributes.push_back(std::move(attr));
    a.vertexAttributeValues.push_back(std::move(values));
  }

  a.normalIndex = getField<std::vector<int>>(geom, "normalIndex", {});
  a.colorIndex = getField<std::vector<int>>(geom, "colorIndex", {});
  a.texCoordIndex = getField<std::vector<int>>(geom, "texCoordIndex", {});

  a.normalPerVertex = getField<SFBool>(geom, "normalPerVertex", true);
  a.colorPerVertex = getField<SFBool>(geom, "colorPerVertex", true);
  return a;
}

void emitTri(MeshData &m, const SFVec3f &a, const SFVec3f &b, const SFVec3f &c,
             const SFVec3f &na, const SFVec3f &nb, const SFVec3f &nc,
             const SFVec2f &ta, const SFVec2f &tb, const SFVec2f &tc) {
  auto base = static_cast<std::uint32_t>(m.positions.size());
  m.positions.push_back(a);
  m.positions.push_back(b);
  m.positions.push_back(c);
  m.indices.push_back(base);
  m.indices.push_back(base + 1);
  m.indices.push_back(base + 2);
  m.normals.push_back(na);
  m.normals.push_back(nb);
  m.normals.push_back(nc);
  m.texcoords.push_back(ta);
  m.texcoords.push_back(tb);
  m.texcoords.push_back(tc);
}


float seamShiftedS(int j, int n) {
  float s = static_cast<float>(j) / static_cast<float>(n) + 0.5f;
  return s - std::floor(s);
}

void tessellateBox(MeshData &m, const SFVec3f &size) {
  const float hx = size.x * 0.5f, hy = size.y * 0.5f, hz = size.z * 0.5f;
  // Each face: outward normal + its four corners listed CCW as seen from
  // outside (so the geometric CCW normal == the face normal).
  struct Face {
    SFVec3f n;
    SFVec3f v0, v1, v2, v3;
  };
  const Face faces[6] = {
      // +X
      {{1, 0, 0}, {hx, -hy, hz}, {hx, -hy, -hz}, {hx, hy, -hz}, {hx, hy, hz}},
      // -X
      {{-1, 0, 0},
       {-hx, -hy, -hz},
       {-hx, -hy, hz},
       {-hx, hy, hz},
       {-hx, hy, -hz}},
      // +Y
      {{0, 1, 0}, {-hx, hy, hz}, {hx, hy, hz}, {hx, hy, -hz}, {-hx, hy, -hz}},
      // -Y
      {{0, -1, 0},
       {-hx, -hy, -hz},
       {hx, -hy, -hz},
       {hx, -hy, hz},
       {-hx, -hy, hz}},
      // +Z
      {{0, 0, 1}, {-hx, -hy, hz}, {hx, -hy, hz}, {hx, hy, hz}, {-hx, hy, hz}},
      // -Z
      {{0, 0, -1},
       {hx, -hy, -hz},
       {-hx, -hy, -hz},
       {-hx, hy, -hz},
       {hx, hy, -hz}},
  };
  // default texcoords: each face maps the unit square [0,1]x[0,1] across
  // its 4 corners, listed in the same CCW v0,v1,v2,v3 order as above:
  //   v0->(0,0)  v1->(1,0)  v2->(1,1)  v3->(0,1).
  const SFVec2f t0{0.0f, 0.0f}, t1{1.0f, 0.0f}, t2{1.0f, 1.0f}, t3{0.0f, 1.0f};
  for (const Face &f : faces) {
    emitTri(m, f.v0, f.v1, f.v2, f.n, f.n, f.n, t0, t1, t2);
    emitTri(m, f.v0, f.v2, f.v3, f.n, f.n, f.n, t0, t2, t3);
  }
}

void tessellateSphere(MeshData &m, float radius, int rings, int segments) {
  if (rings < 2)
    rings = 2;
  if (segments < 3)
    segments = 3;
  const float pi = 3.14159265358979323846f;
  // Lattice of (rings+1) x (segments+1) positions; phi from +Y pole (0) down.
  const auto vert = [&](int i, int j) {
    const float phi = pi * static_cast<float>(i) / static_cast<float>(rings);
    const float theta =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(segments);
    const float sinPhi = std::sin(phi), cosPhi = std::cos(phi);
    // Outward radial direction; +Y at i=0, -Y at i=rings.
    return SFVec3f{sinPhi * std::sin(theta), cosPhi, sinPhi * std::cos(theta)};
  };
  // Default texcoords: s wraps 0..1 CCW-from-above with the seam
  // at the back (-Z meridian, §13.3.7), via seamShiftedS + the per-slice wrap
  // fix. t = 0 at the -Y (south) pole .. 1 at the +Y (north) pole. Since phi
  // runs 0 at +Y to pi at -Y, t = 1 - i/rings.
  const auto tFor = [&](int i) {
    return 1.0f - static_cast<float>(i) / static_cast<float>(rings);
  };
  for (int i = 0; i < rings; ++i)
    for (int j = 0; j < segments; ++j) {
      const SFVec3f n00 = vert(i, j), n01 = vert(i, j + 1);
      const SFVec3f n10 = vert(i + 1, j), n11 = vert(i + 1, j + 1);
      float sL = seamShiftedS(j, segments), sR = seamShiftedS(j + 1, segments);
      if (sR <= sL)
        sR += 1.0f; // seam slice closes to 1.0 (no texture reversal)
      const float tT = tFor(i), tB = tFor(i + 1);
      const SFVec2f t00{sL, tT}, t01{sR, tT};
      const SFVec2f t10{sL, tB}, t11{sR, tB};
      const auto P = [&](const SFVec3f &n) {
        return SFVec3f{n.x * radius, n.y * radius, n.z * radius};
      };
      // CCW from outside. The top row (i==0) is a fan to the +Y pole and the
      // bottom row (i==rings-1) a fan to the -Y pole — each contributes one
      // triangle; the (rings-2) middle bands contribute the full quad (two
      // triangles). Total = S*2*(rings-1).
      // Top row (i==0): n00 and n01 coincide at the +Y pole, so the
      //   (n00,n11,n01) half is degenerate — keep only (n00,n10,n11).
      // Bottom row (i==rings-1): n10 and n11 coincide at the -Y pole, so the
      //   (n00,n10,n11) half is degenerate — keep only (n00,n11,n01).
      if (i != rings - 1)
        emitTri(m, P(n00), P(n10), P(n11), n00, n10, n11, t00, t10, t11);
      if (i != 0)
        emitTri(m, P(n00), P(n11), P(n01), n00, n11, n01, t00, t11, t01);
    }
}

void tessellateCone(MeshData &m, float bottomRadius, float height, int slices,
                    bool side, bool bottom) {
  if (slices < 3)
    slices = 3;
  const float pi = 3.14159265358979323846f;
  const float top = height * 0.5f, bot = -height * 0.5f;
  const SFVec3f apex{0.0f, top, 0.0f};
  // Side-slant for outward normals: the lateral normal tilts up by the cone's
  // half-angle. nY component = bottomRadius / slant; radial component scaled.
  const float slant = std::sqrt(bottomRadius * bottomRadius + height * height);
  const float nY = (slant > 0.0f) ? bottomRadius / slant : 0.0f;
  const float nR = (slant > 0.0f) ? height / slant : 1.0f;
  const auto ring = [&](int j) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return SFVec3f{bottomRadius * std::sin(a), bot, bottomRadius * std::cos(a)};
  };
  // Outward lateral normal at angle a.
  const auto sideNormal = [&](int j) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return vec3::normalizeOrZero(SFVec3f{nR * std::sin(a), nY, nR * std::cos(a)});
  };
  // Default texcoords. Side: s wraps CCW-from-above with the seam
  // at the back (-Z, §13.3.2) via seamShiftedS + per-slice wrap fix; t = 0 at
  // the base rim .. 1 at the apex. Bottom cap: a circle inscribed in [0,1]^2
  // centred at (0.5,0.5); the cap is right side up when the cone's top is
  // rotated toward -Z: seen from +Z the base then faces the viewer with its +Z
  // rim at the top, so the +Z rim maps to t=1 (capUv y-scale = +0.5).
  const auto capUv = [&](int j, float y) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return SFVec2f{0.5f + 0.5f * std::sin(a), 0.5f + y * std::cos(a)};
  };
  if (side)
    for (int j = 0; j < slices; ++j) {
      const SFVec3f b0 = ring(j), b1 = ring(j + 1);
      const SFVec3f nb0 = sideNormal(j), nb1 = sideNormal(j + 1);
      // Apex normal = average of the two adjacent base normals (seam-stable).
      const SFVec3f na = vec3::normalizeOrZero(
          SFVec3f{(nb0.x + nb1.x) * 0.5f, nb0.y, (nb0.z + nb1.z) * 0.5f});
      float sL = seamShiftedS(j, slices), sR = seamShiftedS(j + 1, slices);
      if (sR <= sL)
        sR += 1.0f; // seam slice closes to 1.0 (no texture reversal)
      // CCW from outside: apex (t=1), b0 (t=0), b1 (t=0). Apex s = midpoint.
      const SFVec2f ta{(sL + sR) * 0.5f, 1.0f};
      const SFVec2f t0{sL, 0.0f}, t1{sR, 0.0f};
      emitTri(m, apex, b0, b1, na, nb0, nb1, ta, t0, t1);
    }
  if (bottom) {
    const SFVec3f dn{0.0f, -1.0f, 0.0f};
    const SFVec3f cen{0.0f, bot, 0.0f};
    const SFVec2f cuv{0.5f, 0.5f};
    for (int j = 0; j < slices; ++j) {
      const SFVec3f b0 = ring(j), b1 = ring(j + 1);
      // Seen from below (outside), CCW order is center, b1, b0.
      emitTri(m, cen, b1, b0, dn, dn, dn, cuv, capUv(j + 1, 0.5f),
              capUv(j, 0.5f));
    }
  }
}

void tessellateCylinder(MeshData &m, float radius, float height, int slices,
                        bool side, bool top, bool bottom) {
  if (slices < 3)
    slices = 3;
  const float pi = 3.14159265358979323846f;
  const float ty = height * 0.5f, by = -height * 0.5f;
  const auto dir = [&](int j) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return SFVec3f{std::sin(a), 0.0f, std::cos(a)};
  };
  const auto at = [&](const SFVec3f &d, float y) {
    return SFVec3f{d.x * radius, y, d.z * radius};
  };
  // Default texcoords. Side: s wraps CCW-from-above with the seam
  // at the back (-Z, §13.3.3) via seamShiftedS + per-slice wrap fix; t = 0 at
  // the bottom rim .. 1 at the top rim. Caps: a circle inscribed in [0,1]^2
  // centred at (0.5,0.5). Seen from +Z, tilting the top toward +Z swings the
  // top cap's +Z rim down, so the top is upright with its -Z rim at t=1 (capUv
  // y-scale = -0.5); tilting it toward -Z shows the bottom with its +Z rim up
  // (+Z rim -> t=1, capUv y-scale = +0.5).
  const auto capUv = [&](int j, float yScale) {
    const float a =
        2.0f * pi * static_cast<float>(j) / static_cast<float>(slices);
    return SFVec2f{0.5f + 0.5f * std::sin(a), 0.5f + yScale * std::cos(a)};
  };
  if (side)
    for (int j = 0; j < slices; ++j) {
      const SFVec3f d0 = dir(j), d1 = dir(j + 1);
      const SFVec3f t0 = at(d0, ty), t1 = at(d1, ty);
      const SFVec3f b0 = at(d0, by), b1 = at(d1, by);
      float s0 = seamShiftedS(j, slices), s1 = seamShiftedS(j + 1, slices);
      if (s1 <= s0)
        s1 += 1.0f; // seam slice closes to 1.0 (no texture reversal)
      const SFVec2f uB0{s0, 0.0f}, uB1{s1, 0.0f}, uT0{s0, 1.0f}, uT1{s1, 1.0f};
      // CCW from outside: (b0, b1, t1) + (b0, t1, t0).
      emitTri(m, b0, b1, t1, d0, d1, d1, uB0, uB1, uT1);
      emitTri(m, b0, t1, t0, d0, d1, d0, uB0, uT1, uT0);
    }
  if (top) {
    const SFVec3f up{0.0f, 1.0f, 0.0f};
    const SFVec3f cen{0.0f, ty, 0.0f};
    const SFVec2f cuv{0.5f, 0.5f};
    for (int j = 0; j < slices; ++j) {
      const SFVec3f a = at(dir(j), ty), b = at(dir(j + 1), ty);
      // Seen from above (outside), CCW order is center, a, b.
      emitTri(m, cen, a, b, up, up, up, cuv, capUv(j, -0.5f),
              capUv(j + 1, -0.5f));
    }
  }
  if (bottom) {
    const SFVec3f dn{0.0f, -1.0f, 0.0f};
    const SFVec3f cen{0.0f, by, 0.0f};
    const SFVec2f cuv{0.5f, 0.5f};
    for (int j = 0; j < slices; ++j) {
      const SFVec3f a = at(dir(j), by), b = at(dir(j + 1), by);
      // Seen from below (outside), CCW order is center, b, a.
      emitTri(m, cen, b, a, dn, dn, dn, cuv, capUv(j + 1, 0.5f),
              capUv(j, 0.5f));
    }
  }
}





SFVec3f rotateAxisAngle(const SFVec3f &v, const SFVec3f &axis, float angle) {
  const float len = vec3::length(axis);
  if (len <= 1e-12f || angle == 0.0f)
    return v; // identity rotation.
  const SFVec3f k{axis.x / len, axis.y / len, axis.z / len};
  const float c = std::cos(angle), s = std::sin(angle);
  const SFVec3f kxv = vec3::cross(k, v);
  const float kdv = vec3::dot(k, v);
  return SFVec3f{v.x * c + kxv.x * s + k.x * kdv * (1.0f - c),
                 v.y * c + kxv.y * s + k.y * kdv * (1.0f - c),
                 v.z * c + kxv.z * s + k.z * kdv * (1.0f - c)};
}

// Both lattice emitters expand each triangle into three parallel corners.
static void reserveLatticeCorners(MeshData &m, std::size_t count) {
  m.positions.reserve(m.positions.size() + count);
  m.normals.reserve(m.normals.size() + count);
  m.indices.reserve(m.indices.size() + count);
  m.latticeIndex.reserve(m.latticeIndex.size() + count);
}

void tessellateExtrusion(MeshData &m, const std::vector<SFVec2f> &crossSection,
                         const std::vector<SFVec3f> &spine,
                         const std::vector<SFRotation> &orientation,
                         const std::vector<SFVec2f> &scale, bool beginCap,
                         bool endCap, bool convex, bool ccw, float creaseAngle,
                         bool genTexCoords) {
  const int ns = static_cast<int>(spine.size());
  const int nc = static_cast<int>(crossSection.size());
  if (ns < 2 || nc < 2)
    return;

  // Closed cross-section (first vertex coincides with last) per the spec.
  const float eps = 1e-7f;
  const auto coincident3 = [&](const SFVec3f &a, const SFVec3f &b) {
    return vec3::length(vec3::sub(a, b)) < eps;
  };
  const bool csClosed =
      std::fabs(crossSection[0].x - crossSection[nc - 1].x) < eps &&
      std::fabs(crossSection[0].y - crossSection[nc - 1].y) < eps;

  // (ADR-0031, §13.3.5.4.5): fewer than 2 distinct
  // (coincident-collapsed) spine points => nothing is rendered. The element
  // count guard above (ns<2) does not catch a spine of repeated coincident
  // points, which has no defined SCP plane. Two distinct points exist iff some
  // point differs from the first (linear; the spine is untrusted input).
  if (std::none_of(spine.begin() + 1, spine.end(),
                   [&](const SFVec3f &p) { return !coincident3(p, spine[0]); }))
    return;

  // SF-or-MF clamp-to-last picker.
  const auto pickScale = [&](int i) -> SFVec2f {
    if (scale.empty())
      return SFVec2f{1.0f, 1.0f};
    return scale[i < static_cast<int>(scale.size())
                     ? i
                     : static_cast<int>(scale.size()) - 1];
  };
  const auto pickOrient = [&](int i) -> SFRotation {
    if (orientation.empty())
      return SFRotation{0.0f, 0.0f, 1.0f, 0.0f};
    return orientation[i < static_cast<int>(orientation.size())
                           ? i
                           : static_cast<int>(orientation.size()) - 1];
  };

  // Build the per-section SCP frame (Y tangent, Z plane-normal, X = YxZ) over
  // the spine with coincident consecutive points merged (§13.3.5.4.4: each of
  // them gets the one SCP of the merged point).
  std::vector<int> owner(ns);
  std::vector<SFVec3f> uniq;
  uniq.reserve(ns);
  for (int i = 0; i < ns; ++i) {
    if (uniq.empty() || !coincident3(spine[i], uniq.back()))
      uniq.push_back(spine[i]);
    owner[i] = static_cast<int>(uniq.size()) - 1;
  }
  const int nu = static_cast<int>(uniq.size());
  const bool uniqClosed = nu >= 3 && coincident3(uniq[0], uniq[nu - 1]);
  std::vector<SFVec3f> fX(nu), fY(nu), fZ(nu);
  SFVec3f prevY{0, 1, 0}, prevZ{0, 0, 1};
  bool haveY = false, haveZ = false;

  // Tangent (Y) at merged point i.
  const auto tangentAt = [&](int i) -> SFVec3f {
    if (i == 0 || i == nu - 1) {
      if (uniqClosed)
        return vec3::sub(uniq[1], uniq[nu - 2]);
      return i == 0 ? vec3::sub(uniq[1], uniq[0])
                    : vec3::sub(uniq[nu - 1], uniq[nu - 2]);
    }
    return vec3::sub(uniq[i + 1], uniq[i - 1]);
  };

  // First pass: tangents (Y). Degenerate => inherit previous.
  for (int i = 0; i < nu; ++i) {
    SFVec3f t = tangentAt(i);
    if (vec3::length(t) < eps) {
      fY[i] = haveY ? prevY : SFVec3f{0, 1, 0};
    } else {
      const float l = vec3::length(t);
      fY[i] = SFVec3f{t.x / l, t.y / l, t.z / l};
      prevY = fY[i];
      haveY = true;
    }
  }
  // Second pass: plane-normal Z. For an interior point the normal of the plane
  // through (prev,this,next); the ends of an open spine take the adjacent
  // interior Z; a collinear plane inherits the previous Z (the first defined
  // one before it). A Z opposing the previous one is flipped (§13.3.5.3 step 7).
  for (int i = 0; i < nu; ++i) {
    SFVec3f z{0, 0, 0};
    if (i > 0 && i < nu - 1) {
      z = vec3::cross(vec3::sub(uniq[i + 1], uniq[i]),
                      vec3::sub(uniq[i - 1], uniq[i]));
    } else if (uniqClosed) {
      z = vec3::cross(vec3::sub(uniq[1], uniq[0]),
                      vec3::sub(uniq[nu - 2], uniq[0]));
    }
    if (vec3::length(z) < eps) {
      fZ[i] = haveZ ? prevZ : SFVec3f{0, 0, 0}; // resolve below if never seen.
    } else {
      const float l = vec3::length(z);
      SFVec3f zn{z.x / l, z.y / l, z.z / l};
      if (haveZ && vec3::dot(zn, prevZ) < 0.0f)
        zn = SFVec3f{-zn.x, -zn.y, -zn.z}; // keep frame from inverting.
      fZ[i] = zn;
      prevZ = zn;
      haveZ = true;
    }
  }
  if (!haveZ) {
    // §13.3.5.4.3: a wholly collinear spine uses, at every point, the rotation
    // taking +Y to the first segment (180 degrees about Z when that points
    // along -Y).
    const SFVec3f d = vec3::normalizeOrZero(vec3::sub(uniq[1], uniq[0]));
    SFVec3f x{1, 0, 0}, z{0, 0, 1};
    const SFVec3f axis = vec3::cross(SFVec3f{0, 1, 0}, d);
    if (vec3::length(axis) < eps) {
      if (d.y < 0.0f)
        x = SFVec3f{-1, 0, 0};
    } else {
      const float angle = std::acos(std::clamp(d.y, -1.0f, 1.0f));
      x = rotateAxisAngle(x, axis, angle);
      z = rotateAxisAngle(z, axis, angle);
    }
    for (int i = 0; i < nu; ++i) {
      fX[i] = x;
      fY[i] = d;
      fZ[i] = z;
    }
  } else {
    // Backfill the leading collinear points with the first defined Z.
    SFVec3f fill{0, 0, 1};
    for (int i = 0; i < nu; ++i)
      if (vec3::length(fZ[i]) >= eps) {
        fill = fZ[i];
        break;
      }
    for (int i = 0; i < nu; ++i)
      if (vec3::length(fZ[i]) < eps)
        fZ[i] = fill;
    if (uniqClosed) { // the first and last points share one SCP.
      fY[nu - 1] = fY[0];
      fZ[nu - 1] = fZ[0];
    }
    // X = Y x Z (re-orthogonalize so the frame stays right-handed even when
    // the raw spine-plane Z is not exactly perpendicular to the tangent Y).
    for (int i = 0; i < nu; ++i) {
      SFVec3f x = vec3::cross(fY[i], fZ[i]);
      float l = vec3::length(x);
      if (l < eps) { // Y and Z parallel — rebuild an arbitrary perpendicular.
        const SFVec3f &y = fY[i];
        SFVec3f ref =
            (std::fabs(y.y) < 0.9f) ? SFVec3f{0, 1, 0} : SFVec3f{1, 0, 0};
        x = vec3::cross(y, ref);
        l = vec3::length(x);
      }
      fX[i] = (l > eps) ? SFVec3f{x.x / l, x.y / l, x.z / l} : SFVec3f{1, 0, 0};
      // Re-derive Z = X x Y to guarantee orthonormality.
      SFVec3f z = vec3::cross(fX[i], fY[i]);
      float lz = vec3::length(z);
      fZ[i] = (lz > eps) ? SFVec3f{z.x / lz, z.y / lz, z.z / lz} : fZ[i];
    }
  }
  std::vector<SFVec3f> axX(ns), axY(ns), axZ(ns);
  for (int i = 0; i < ns; ++i) {
    axX[i] = fX[owner[i]];
    axY[i] = fY[owner[i]];
    axZ[i] = fZ[owner[i]];
  }
  // Place every (section, crossSection vertex) into world-local space.
  // vertex[i*nc + k] = the position of cross-section vertex k at spine point i.
  std::vector<SFVec3f> verts(static_cast<std::size_t>(ns) * nc);
  for (int i = 0; i < ns; ++i) {
    const SFVec2f sc = pickScale(i);
    const SFRotation rot = pickOrient(i);
    const SFVec3f rax{rot.x, rot.y, rot.z};
    for (int k = 0; k < nc; ++k) {
      const SFVec2f &cv = crossSection[k];
      // Scale in the Y=0 plane, rotate by the orientation relative to the SCP
      // (§13.3.5.3: a (0 1 0) rotation twists about the spine), then map into
      // the SCP: X -> SCPxAxis, Y -> SCPyAxis, Z -> SCPzAxis.
      const SFVec3f r =
          rotateAxisAngle(SFVec3f{cv.x * sc.x, 0.0f, cv.y * sc.y}, rax, rot.angle);
      const SFVec3f local{axX[i].x * r.x + axY[i].x * r.y + axZ[i].x * r.z,
                          axX[i].y * r.x + axY[i].y * r.y + axZ[i].y * r.z,
                          axX[i].z * r.x + axY[i].z * r.y + axZ[i].z * r.z};
      verts[static_cast<std::size_t>(i) * nc + k] = SFVec3f{
          local.x + spine[i].x, local.y + spine[i].y, local.z + spine[i].z};
    }
  }

  // default (implicit) texture-coordinate parameterization.
  // ISO/IEC 19775-1 (Extrusion, texCoord NULL — Extrusion has no authored
  // TextureCoordinate field, so this is the only mapping):
  //   * side walls: S runs around the cross-section by accumulated chord length
  //       sParam[k] = (sum |crossSection[m]-crossSection[m-1]|, m<=k) /
  //       perimeter;
  //     T runs along the spine by accumulated spine length
  //       tParam[i] = (spine length up to section i) / total spine length.
  //   * begin/end caps: the cross-section's own 2D coordinates normalized to
  //   the
  //     cross-section's 2D bbox -> (s,t) in [0,1] across the cap.
  // Guards a zero-length spine / cross-section to 0 (no div-by-zero).
  // genTexCoords is the dispatcher's "no authored TextureCoordinate" switch
  // (always true for Extrusion); when false (paths that do not need UVs)
  // texcoords stay empty.
  std::vector<float> sParam(
      nc, 0.0f); // per cross-section vertex, around-perimeter.
  std::vector<float> tParam(ns, 0.0f); // per section, along-spine.
  SFVec2f csLo = crossSection[0],
          csHi = crossSection[0]; // cross-section 2D bbox.
  if (genTexCoords) {
    // S: accumulated cross-section chord length, normalized to total perimeter.
    float csAccum = 0.0f;
    for (int k = 1; k < nc; ++k) {
      const float dx = crossSection[k].x - crossSection[k - 1].x;
      const float dy = crossSection[k].y - crossSection[k - 1].y;
      csAccum += std::sqrt(dx * dx + dy * dy);
      sParam[k] = csAccum;
    }
    const float csTotal = csAccum;
    const float invCs = (csTotal > 0.0f) ? 1.0f / csTotal : 0.0f;
    for (int k = 0; k < nc; ++k)
      sParam[k] *= invCs;
    // T: accumulated spine length, normalized to total spine length.
    float spAccum = 0.0f;
    for (int i = 1; i < ns; ++i) {
      spAccum += vec3::length(vec3::sub(spine[i], spine[i - 1]));
      tParam[i] = spAccum;
    }
    const float spTotal = spAccum;
    const float invSp = (spTotal > 0.0f) ? 1.0f / spTotal : 0.0f;
    for (int i = 0; i < ns; ++i)
      tParam[i] *= invSp;
    // Cross-section 2D bbox for the cap mapping.
    for (int k = 0; k < nc; ++k) {
      csLo.x = std::min(csLo.x, crossSection[k].x);
      csLo.y = std::min(csLo.y, crossSection[k].y);
      csHi.x = std::max(csHi.x, crossSection[k].x);
      csHi.y = std::max(csHi.y, crossSection[k].y);
    }
  }
  const float csSizeX = csHi.x - csLo.x, csSizeY = csHi.y - csLo.y;
  // Cap mapping per ISO/IEC 19775-1 (Extrusion): the cross-section is uniformly
  // scaled so the larger dimension (X or Z) ranges 0..1 — aspect-preserved, not
  // a per-axis stretch. The smaller axis then ranges 0..(smaller/larger).
  const float csMax = (std::max)(csSizeX, csSizeY);
  const float invCs = (csMax > 0.0f) ? 1.0f / csMax : 0.0f;
  // Side-wall UV for the corner at (section i, cross-section vertex k).
  const auto sideUv = [&](int i, int k) -> SFVec2f {
    return SFVec2f{sParam[k], tParam[i]};
  };
  const auto capUv = [&](int k) -> SFVec2f {
    return SFVec2f{(crossSection[k].x - csLo.x) * invCs,
                   (crossSection[k].y - csLo.y) * invCs};
  };

  const int capCount = csClosed ? nc - 1 : nc; // skip duplicate closing vertex.
  std::vector<std::array<int, 3>> capTriangles;
  if (!convex && capCount >= 3) {
    std::vector<SFVec3f> capPoints;
    capPoints.reserve(capCount);
    for (int k = 0; k < capCount; ++k)
      capPoints.push_back({crossSection[k].x, 0, crossSection[k].y});
    // §13.3.5.6 / §11.2.3: a concave cap still covers only its polygon.
    capTriangles = earClipPolygon(capPoints);
  } else {
    for (int k = 1; k + 1 < capCount; ++k)
      capTriangles.push_back({0, k, k + 1});
  }

  const std::size_t sideCorners = static_cast<std::size_t>(ns - 1) * (nc - 1) * 6;
  const std::size_t corners = sideCorners + capTriangles.size() * 3 * (beginCap + endCap);
  reserveLatticeCorners(m, corners);
  if (genTexCoords)
    m.texcoords.reserve(m.texcoords.size() + corners);

  const auto lid = [&](int i, int k) {
    return static_cast<std::uint32_t>(i * nc + k);
  };
  // Emit a flat-normal triangle (a,b,c), retaining the lattice id of each
  // source (section,crossSectionVertex) and, when genTexCoords, the per-corner
  // UV (ua,ub,uc) parallel to positions. As for the other generated geometry,
  // ccw=FALSE keeps the vertex order (MeshData::ccw tells the renderer which
  // winding is front) and reverses the generated normal (§13.3.5).
  const auto emit = [&](std::uint32_t la, std::uint32_t lb, std::uint32_t lc,
                        const SFVec3d &area, SFVec2f ua, SFVec2f ub, SFVec2f uc) {
    const SFVec3f &a = verts[la], &b = verts[lb], &c = verts[lc];
    auto base = static_cast<std::uint32_t>(m.positions.size());
    m.positions.push_back(a);
    m.positions.push_back(b);
    m.positions.push_back(c);
    m.indices.push_back(base);
    m.indices.push_back(base + 1);
    m.indices.push_back(base + 2);
    m.latticeIndex.push_back(la);
    m.latticeIndex.push_back(lb);
    m.latticeIndex.push_back(lc);
    // The side split already computed this triangle's area vector. Its
    // magnitude serves both the normal and the near-collinearity test.
    const double len = std::hypot(area.x, area.y, area.z);
    const double edge = std::max({double(vec3::length(vec3::sub(b, a))),
                                  double(vec3::length(vec3::sub(c, b))),
                                  double(vec3::length(vec3::sub(a, c)))});
    const bool degenerate = len == 0 || len <= 1e-6 * edge * edge;
    SFVec3f n = degenerate ? SFVec3f{} : SFVec3f{float(area.x / len), float(area.y / len),
                                                  float(area.z / len)};
    if (!ccw)
      n = SFVec3f{-n.x, -n.y, -n.z};
    m.normals.push_back(n);
    m.normals.push_back(n);
    m.normals.push_back(n);
    if (genTexCoords) {
      m.texcoords.push_back(ua);
      m.texcoords.push_back(ub);
      m.texcoords.push_back(uc);
    }
  };

  const std::size_t firstCorner = m.normals.size();
  // Side walls: quad band between section i and i+1, vertex k and k+1.
  // CCW-as-authored quad (k,i)-(k+1,i)-(k+1,i+1)-(k,i+1) split into two
  // tris. Each corner's UV is the side parameterization at its (section,
  // csVertex).
  // A concave quad (a twist between coincident spine points makes one) is
  // split along its other diagonal, the one inside it: of the two splits the
  // one whose worse triangle faces the quad's normal more is taken.
  const auto along = [](const SFVec3d &t, const SFVec3d &n) {
    return t.x * n.x + t.y * n.y + t.z * n.z;
  };
  for (int i = 0; i + 1 < ns; ++i)
    for (int k = 0; k + 1 < nc; ++k) {
      const auto la = lid(i, k), lb = lid(i, k + 1);
      const auto lc = lid(i + 1, k + 1), ld = lid(i + 1, k);
      const SFVec3f &a = verts[la], &b = verts[lb], &c = verts[lc], &d = verts[ld];
      const SFVec3d abc = triangleAreaVector(a, b, c),
                    acd = triangleAreaVector(a, c, d),
                    abd = triangleAreaVector(a, b, d),
                    bcd = triangleAreaVector(b, c, d);
      const SFVec3d quad{abc.x + acd.x, abc.y + acd.y, abc.z + acd.z};
      const double first = std::min(along(abc, quad), along(acd, quad));
      const double second = std::min(along(abd, quad), along(bcd, quad));
      if (first >= second) {
        emit(la, lb, lc, abc, sideUv(i, k), sideUv(i, k + 1),
             sideUv(i + 1, k + 1));
        emit(la, lc, ld, acd, sideUv(i, k), sideUv(i + 1, k + 1),
             sideUv(i + 1, k));
      } else {
        emit(la, lb, ld, abd, sideUv(i, k), sideUv(i, k + 1),
             sideUv(i + 1, k));
        emit(lb, lc, ld, bcd, sideUv(i, k + 1),
             sideUv(i + 1, k + 1), sideUv(i + 1, k));
      }
    }

  // Caps: fan over the closed cross-section at the first/last spine point.
  // - The cap winding is the spec's: beginCap faces -Y (toward the spine
  // start), endCap faces +Y. We fan v0,vk,vk+1 over the cross-section; ccw=FALSE
  // flips the normal in emit(). beginCap uses reversed order so its outward face opposes
  // endCap. Cap UVs use the cross-section's own 2D coords normalized to the
  // bbox.
  const auto emitCap = [&](int section, int a, int b, int c) {
    const auto la = lid(section, a), lb = lid(section, b), lc = lid(section, c);
    emit(la, lb, lc, triangleAreaVector(verts[la], verts[lb], verts[lc]),
         capUv(a), capUv(b), capUv(c));
  };
  if (beginCap)
    for (const auto &tri : capTriangles)
      emitCap(0, tri[0], tri[2], tri[1]);
  const std::size_t endCapStart = m.normals.size();
  if (endCap)
    for (const auto &tri : capTriangles)
      emitCap(ns - 1, tri[0], tri[1], tri[2]);

  // creaseAngle smoothing over the sides (§11.2.3): faces sharing a vertex
  // position are adjacent, so the seam of a closed crossSection or spine is
  // smoothed like any other edge. A planar quadrilateral counts once. Cap
  // corners keep their cap's normal, along the SCP's Y axis (§13.3.5.6).
  // creaseAngle==0 => flat output.
  if (creaseAngle > 0.0f) {
    const std::size_t n = m.normals.size();
    std::vector<std::uint32_t> key(n), face(n / 3);
    std::map<std::array<float, 3>, std::uint32_t> byPosition;
    constexpr auto unassigned = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> vertexKey(verts.size(), unassigned);
    auto next = static_cast<std::uint32_t>(0);
    for (std::size_t c = 0; c < n; ++c) {
      const bool side = c >= firstCorner && c < firstCorner + sideCorners;
      if (!side) {
        key[c] = next++;
        continue;
      }
      // The last vertex of a closed crossSection is its first.
      auto la = m.latticeIndex[c];
      if (csClosed && la % nc == static_cast<std::uint32_t>(nc - 1))
        la -= nc - 1;
      auto &id = vertexKey[la];
      if (id == unassigned) {
        const SFVec3f &p = verts[la];
        const auto [it, added] = byPosition.try_emplace({p.x, p.y, p.z}, next);
        if (added)
          ++next;
        id = it->second;
      }
      key[c] = id;
    }
    for (std::size_t t = 0; t < n / 3; ++t) {
      const std::size_t c = t * 3;
      if (c >= firstCorner && c < firstCorner + sideCorners) {
        // The quad's two triangles are one face when they are coplanar.
        const std::size_t q = (c - firstCorner) / 6;
        const bool second = (c - firstCorner) % 6 == 3;
        const bool planar =
            vec3::dot(m.normals[firstCorner + q * 6], m.normals[firstCorner + q * 6 + 3]) >
            1.0f - 1e-6f;
        face[t] = static_cast<std::uint32_t>(2 * q + (second && !planar ? 1 : 0));
      } else {
        // Every triangle of one cap is one face.
        const std::size_t base = 2 * static_cast<std::size_t>(ns - 1) * static_cast<std::size_t>(nc - 1);
        face[t] = static_cast<std::uint32_t>(
            c < firstCorner ? base + t : base + n / 3 + (c < endCapStart ? 0 : 1));
      }
    }
    creaseSmoothNormals(m, key, creaseAngle, &face);
  }
  m.hasNormals = !m.normals.empty();
}

// Geometry2D (§14): the eight 2D nodes live in the XY plane (z = 0) and carry
// no `coord` child, so they are dispatched before the generic coord guard.
// Arc2D/Circle2D/Polyline2D emit Topology::Lines and Polypoint2D emits
// Topology::Points (both unlit, solid=false).
// ArcClose2D/Disk2D/Rectangle2D/TriangleSet2D emit Topology::Triangles with +Z
// normals and `solid` carried verbatim from the node field. Texture coordinates
// follow the §14 2D convention: the geometry's XY bounding box mapped to [0,1]^2
// (Rectangle2D and Disk2D map their bounding square, which is the same box);
// TriangleSet2D's authored texCoord, when present, wins.
//
// tessellation count: the circular primitives use one chord per
// kGeometry2DAngleStep radians. A full circle therefore gets 64 chords
// (5.625° each); a partial sweep rounds up to at least one chord. This is
// finer than the analytic primitives' default radialSlices=24 because a 2D
// circle is usually the whole silhouette, where a coarse chord count reads as
// a polygon.
constexpr float kGeometry2DAngleStep = 6.28318530717958647692f / 64.0f;
constexpr float kGeometry2DTwoPi = 6.28318530717958647692f;

// Number of chords spanning `sweep` radians at kGeometry2DAngleStep; 0 for a
// non-positive sweep (a degenerate arc emits nothing).
int sweepChordCount(float sweep) {
  if (!(sweep > 0.0f))
    return 0;
  // A sweep a whole number of steps long, give or take float noise, takes
  // exactly that many chords, so its vertices land on the cardinal angles.
  const int n = static_cast<int>(std::ceil(sweep / kGeometry2DAngleStep - 1e-3f));
  return std::max(1, n);
}

// The arc sweep is shared with the bounds pass so meshes and bounds agree.
using geombounds::geom2DArcSweep;

void push2DLineVertex(MeshData &m, float x, float y) {
  m.positions.push_back(SFVec3f{x, y, 0.0f});
  m.indices.push_back(static_cast<std::uint32_t>(m.indices.size()));
}

// Arc2D / Circle2D: a linear circular arc (a full circle when sweep == 2π) as
// Topology::Lines — consecutive endpoint pairs so a GL_LINES draw covers it.
void emitCircleArcLines(MeshData &m, float radius, float startAngle,
                        float sweep) {
  const int segs = sweepChordCount(sweep);
  if (!(radius > 0.0f) || segs == 0)
    return;
  m.topology = Topology::Lines;
  m.solid = false;
  const float inv = 1.0f / static_cast<float>(segs);
  for (int k = 0; k < segs; ++k) {
    const float a0 = startAngle + sweep * static_cast<float>(k) * inv;
    const float a1 = startAngle + sweep * static_cast<float>(k + 1) * inv;
    push2DLineVertex(m, radius * std::cos(a0), radius * std::sin(a0));
    push2DLineVertex(m, radius * std::cos(a1), radius * std::sin(a1));
  }
}

// Push one CCW triangle in the z=0 plane with a +Z normal per corner.
void push2DTriangle(MeshData &m, const SFVec3f &a, const SFVec3f &b,
                    const SFVec3f &c) {
  const std::uint32_t base = static_cast<std::uint32_t>(m.positions.size());
  m.positions.push_back(a);
  m.positions.push_back(b);
  m.positions.push_back(c);
  m.indices.push_back(base);
  m.indices.push_back(base + 1);
  m.indices.push_back(base + 2);
  m.normals.push_back(SFVec3f{0, 0, 1});
  m.normals.push_back(SFVec3f{0, 0, 1});
  m.normals.push_back(SFVec3f{0, 0, 1});
}

// Map the mesh's XY bounding box to [0,1]^2 (the §14 2D texture convention).
void map2DBoxToUnitSquare(MeshData &m, const SFVec3f &lo, const SFVec3f &hi) {
  const float invX = (hi.x - lo.x > 0.0f) ? 1.0f / (hi.x - lo.x) : 0.0f;
  const float invY = (hi.y - lo.y > 0.0f) ? 1.0f / (hi.y - lo.y) : 0.0f;
  m.texcoords.clear();
  m.texcoords.reserve(m.positions.size());
  for (const SFVec3f &p : m.positions)
    m.texcoords.push_back(SFVec2f{(p.x - lo.x) * invX, (p.y - lo.y) * invY});
}

void map2DBoundsToUnitSquare(MeshData &m) {
  if (m.positions.empty())
    return;
  SFVec3f lo = m.positions[0], hi = m.positions[0];
  for (const SFVec3f &p : m.positions) {
    lo.x = std::min(lo.x, p.x);
    hi.x = std::max(hi.x, p.x);
    lo.y = std::min(lo.y, p.y);
    hi.y = std::max(hi.y, p.y);
  }
  map2DBoxToUnitSquare(m, lo, hi);
}

// Tessellate one Geometry2D node into `m`. Returns true iff `t` is a
// Geometry2D type (whether or not it produced geometry — a recognized-but-
// degenerate node yields an empty mesh). mesh.ccw/solid were already carried
// from the node fields by buildLocalMesh.
bool buildGeometry2D(MeshData &m, const X3DNode &geom, const std::string &t) {
  using namespace ::x3d::runtime::geombounds;

  if (t == "Arc2D") {
    const float r = getField<float>(geom, "radius", 1.0f);
    const float a0 = getField<float>(geom, "startAngle", 0.0f);
    const float a1 = getField<float>(geom, "endAngle", 1.570796f);
    emitCircleArcLines(m, r, a0, geom2DArcSweep(a0, a1));
    return true;
  }
  if (t == "Circle2D") {
    const float r = getField<float>(geom, "radius", 1.0f);
    emitCircleArcLines(m, r, 0.0f, kGeometry2DTwoPi);
    return true;
  }
  if (t == "Polyline2D") {
    // lineSegments is one open polyline: consecutive points are connected.
    const auto pts = getField<std::vector<SFVec2f>>(geom, "lineSegments", {});
    m.topology = Topology::Lines;
    m.solid = false;
    for (std::size_t i = 0; i + 1 < pts.size(); ++i) {
      push2DLineVertex(m, pts[i].x, pts[i].y);
      push2DLineVertex(m, pts[i + 1].x, pts[i + 1].y);
    }
    return true;
  }
  if (t == "Polypoint2D") {
    const auto pts = getField<std::vector<SFVec2f>>(geom, "point", {});
    m.topology = Topology::Points;
    m.solid = false;
    for (const SFVec2f &p : pts)
      push2DLineVertex(m, p.x, p.y);
    return true;
  }
  if (t == "Rectangle2D") {
    const SFVec2f sz = getField<SFVec2f>(geom, "size", SFVec2f{2.0f, 2.0f});
    const float hx = sz.x * 0.5f, hy = sz.y * 0.5f;
    const SFVec3f v0{-hx, -hy, 0}, v1{hx, -hy, 0}, v2{hx, hy, 0},
        v3{-hx, hy, 0};
    push2DTriangle(m, v0, v1, v2);
    push2DTriangle(m, v0, v2, v3);
    map2DBoundsToUnitSquare(m);
    return true;
  }
  if (t == "TriangleSet2D") {
    const auto v = getField<std::vector<SFVec2f>>(geom, "vertices", {});
    // §14.2.1: every 2D face's front is its +Z side, so a triangle listed
    // clockwise is wound counter-clockwise to face +Z like its normal.
    std::vector<bool> flipped;
    for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
      const SFVec2f &a = v[i];
      SFVec2f b = v[i + 1], c = v[i + 2];
      flipped.push_back((double(b.x) - a.x) * (double(c.y) - a.y) -
                            (double(b.y) - a.y) * (double(c.x) - a.x) <
                        0.0);
      if (flipped.back())
        std::swap(b, c);
      push2DTriangle(m, SFVec3f{a.x, a.y, 0.0f}, SFVec3f{b.x, b.y, 0.0f},
                     SFVec3f{c.x, c.y, 0.0f});
    }
    // Authored texCoord wins; else the §14 bounding-box default. (The 4.0
    // binding carries no texCoord field for TriangleSet2D, so in practice the
    // default path runs; the authored branch covers a future
    // binding that adds it.)
    const auto uvs = [&] {
      if (auto tc = getNode(geom, "texCoord"))
        return getField<std::vector<SFVec2f>>(*tc, "point", {});
      return std::vector<SFVec2f>{};
    }();
    if (uvs.size() >= v.size())
      for (std::size_t i = 0; i + 2 < v.size(); i += 3) {
        const bool f = flipped[i / 3];
        m.texcoords.push_back(uvs[i]);
        m.texcoords.push_back(uvs[f ? i + 2 : i + 1]);
        m.texcoords.push_back(uvs[f ? i + 1 : i + 2]);
      }
    else
      map2DBoundsToUnitSquare(m);
    return true;
  }
  if (t == "Disk2D") {
    const float ro = getField<float>(geom, "outerRadius", 1.0f);
    const float ri = getField<float>(geom, "innerRadius", 0.0f);
    if (!(ro > 0.0f))
      return true; // recognized, empty (degenerate radius)
    // innerRadius == outerRadius (a zero-width annulus) -> a circle LINE.
    if (ri == ro) {
      emitCircleArcLines(m, ro, 0.0f, kGeometry2DTwoPi);
      return true;
    }
    const int segs = sweepChordCount(kGeometry2DTwoPi);
    const float inv = 1.0f / static_cast<float>(segs);
    if (ri <= 0.0f) {
      const SFVec3f c{0, 0, 0};
      for (int k = 0; k < segs; ++k) {
        const float a0 = kGeometry2DTwoPi * static_cast<float>(k) * inv;
        const float a1 = kGeometry2DTwoPi * static_cast<float>(k + 1) * inv;
        push2DTriangle(m, c, SFVec3f{ro * std::cos(a0), ro * std::sin(a0), 0},
                       SFVec3f{ro * std::cos(a1), ro * std::sin(a1), 0});
      }
    } else {
      const float rin = std::min(ri, ro);
      for (int k = 0; k < segs; ++k) {
        const float a0 = kGeometry2DTwoPi * static_cast<float>(k) * inv;
        const float a1 = kGeometry2DTwoPi * static_cast<float>(k + 1) * inv;
        const SFVec3f i0{rin * std::cos(a0), rin * std::sin(a0), 0};
        const SFVec3f o0{ro * std::cos(a0), ro * std::sin(a0), 0};
        const SFVec3f o1{ro * std::cos(a1), ro * std::sin(a1), 0};
        const SFVec3f i1{rin * std::cos(a1), rin * std::sin(a1), 0};
        push2DTriangle(m, i0, o0, o1);
        push2DTriangle(m, i0, o1, i1);
      }
    }
    map2DBoundsToUnitSquare(m);
    return true;
  }
  if (t == "ArcClose2D") {
    const float r = getField<float>(geom, "radius", 1.0f);
    const float a0 = getField<float>(geom, "startAngle", 0.0f);
    const float a1 = getField<float>(geom, "endAngle", 1.570796f);
    const float sweep = geom2DArcSweep(a0, a1);
    const int segs = sweepChordCount(sweep);
    if (!(r > 0.0f) || segs == 0)
      return true; // recognized, empty
    const bool pie = ::x3d::runtime::enumToken(geom, "closureType", "PIE") !=
                     "CHORD";
    const float inv = 1.0f / static_cast<float>(segs);
    std::vector<SFVec3f> p(segs + 1);
    for (int k = 0; k <= segs; ++k) {
      const float a = a0 + sweep * static_cast<float>(k) * inv;
      p[k] = SFVec3f{r * std::cos(a), r * std::sin(a), 0};
    }
    if (pie) {
      const SFVec3f c{0, 0, 0};
      for (int k = 0; k < segs; ++k)
        push2DTriangle(m, c, p[k], p[k + 1]);
    } else {
      // chord: fan from the first arc endpoint; the closing edge p_segs -> p_0
      // is the straight chord between the arc ends.
      for (int k = 1; k < segs; ++k)
        push2DTriangle(m, p[0], p[k], p[k + 1]);
    }
    // Texture over the exact shape's box, so the chord count cannot move it.
    Aabb box;
    geom2DExpandArc(box, r, a0, sweep);
    if (pie)
      box.expand({0, 0, 0});
    map2DBoxToUnitSquare(m, box.min, box.max);
    return true;
  }
  return false;
}

} // namespace x3d::runtime::extract::mesh_detail

namespace x3d::runtime::extract {

namespace {

// X3DNurbsControlCurveNode (NurbsCurve2D / ContourPolyline2D) -> 2D curve def.
// ContourPolyline2D is piecewise-linear, so its control points are the curve's
// degree-1 (order 2) form regardless of any default.
nurbs::Curve2DDef readControlCurve2D(const X3DNode &n) {
  nurbs::Curve2DDef c;
  for (const auto &p : geombounds::getField<std::vector<SFVec2d>>(n, "controlPoint", {}))
    c.cp.push_back(SFVec2f{(float)p.x, (float)p.y});
  c.w = geombounds::getField<std::vector<double>>(n, "weight", {});
  c.knot = geombounds::getField<std::vector<double>>(n, "knot", {});
  c.order = (dynamic_cast<const x3d::nodes::ContourPolyline2D *>(&n) != nullptr)
                ? 2
                : geombounds::getField<SFInt32>(n, "order", 3);
  c.closed = geombounds::getField<SFBool>(n, "closed", false);
  return c;
}

// NurbsCurve (3D) -> curve def, control points off its Coordinate child.
nurbs::CurveDef readTrajectoryCurve3D(const X3DNode &n,
                                     const geo::GeoProjection &projection) {
  nurbs::CurveDef c;
  if (auto cp = geombounds::getNode(n, "controlPoint"))
    c.cp = geombounds::getPointsLenient(*cp, "point", projection);
  c.w = geombounds::getField<std::vector<double>>(n, "weight", {});
  c.knot = geombounds::getField<std::vector<double>>(n, "knot", {});
  c.order = geombounds::getField<SFInt32>(n, "order", 3);
  c.closed = geombounds::getField<SFBool>(n, "closed", false);
  return c;
}

// Shared knot and control-net fields on geometry and NurbsTextureCoordinate.
nurbs::SurfaceDef readSurface(const X3DNode &node,
                              nurbs::NurbsWeightMode weightMode) {
  using namespace geombounds;
  nurbs::SurfaceDef s;
  s.w = getField<MFDouble>(node, "weight", {});
  s.uKnot = getField<MFDouble>(node, "uKnot", {});
  s.vKnot = getField<MFDouble>(node, "vKnot", {});
  s.uDim = getField<SFInt32>(node, "uDimension", 0);
  s.vDim = getField<SFInt32>(node, "vDimension", 0);
  s.uOrder = getField<SFInt32>(node, "uOrder", 3);
  s.vOrder = getField<SFInt32>(node, "vOrder", 3);
  s.uClosed = getField<SFBool>(node, "uClosed", false);
  s.vClosed = getField<SFBool>(node, "vClosed", false);
  s.weightMode = weightMode;
  return s;
}

std::optional<nurbs::SurfaceDef> textureSurface(const X3DNode &texCoord,
                                                const nurbs::SurfaceDef &patch,
                                                int uDimension,
                                                int vDimension) {
  if (texCoord.nodeTypeName() == "NurbsTextureCoordinate") {
    auto texture = readSurface(texCoord, patch.weightMode);
    for (const auto &p :
         geombounds::getField<MFVec2f>(texCoord, "controlPoint", {}))
      texture.cp.push_back({p.x, p.y, 0});
    if (!nurbs::detail::hasSurfaceNet(texture))
      return std::nullopt;
    texture = nurbs::detail::prepareSurface(std::move(texture));
    if (!nurbs::detail::validSurfaceDomain(texture))
      return std::nullopt;
    return texture;
  }
  // Explicit UVs use the same knots and periodic expansion as the geometry.
  const auto type = texCoord.nodeTypeName();
  if (type != "TextureCoordinate" && type != "TextureCoordinate3D" &&
      type != "TextureCoordinate4D")
    return std::nullopt;
  const auto points = mesh_detail::texturePoints2D(texCoord);
  if (points.size() != std::size_t(uDimension) * vDimension ||
      !std::all_of(points.begin(), points.end(), [](const SFVec2f &p) {
        return std::isfinite(p.x) && std::isfinite(p.y);
      }))
    return std::nullopt;
  auto texture = patch;
  texture.weightMode = nurbs::NurbsWeightMode::Euclidean;
  for (int j = 0; j < patch.vDim; ++j)
    for (int i = 0; i < patch.uDim; ++i) {
      const auto &p =
          points[nurbs::detail::sourceIndex(i, j, uDimension, vDimension)];
      texture.cp[std::size_t(j) * patch.uDim + i] = {p.x, p.y, 0};
    }
  return texture;
}

std::vector<SFVec2d> trimSegment(const X3DNode &node, int density,
                                 nurbs::NurbsWeightMode weightMode) {
  using namespace geombounds;
  if (node.nodeTypeName() == "ContourPolyline2D")
    return getField<MFVec2d>(node, "controlPoint", {});
  if (node.nodeTypeName() != "NurbsCurve2D")
    return {};
  auto points = getField<MFVec2d>(node, "controlPoint", {});

  nurbs::BasicCurveDef<SFVec3d> c;
  c.order = getField<SFInt32>(node, "order", 3);
  if (c.order < 2 || points.size() < std::size_t(c.order))
    return {};
  for (const auto &p : points)
    c.cp.push_back({p.x, p.y, 0});
  c.w = getField<MFDouble>(node, "weight", {});
  c.knot = getField<MFDouble>(node, "knot", {});
  c.closed = getField<SFBool>(node, "closed", false);
  c.weightMode = weightMode;
  const int steps = std::max(
      density,
      nurbs::tessellationToSegments(getField<SFInt32>(node, "tessellation", 0),
                                    (int)points.size()));
  c = nurbs::detail::prepareCurve(std::move(c));
  const int n = (int)c.cp.size(), first = c.order - 1;
  if (!nurbs::detail::validControls(c.cp, c.w, c.weightMode) ||
      !nurbs::detail::validKnotDomain(c.knot, n, c.order))
    return {};

  std::vector<double> basis(c.order);
  points.clear();
  auto append = [&](double t) {
    const auto p = nurbs::detail::curvePoint(c, t, basis.data());
    points.push_back({p.x, p.y});
  };
  for (int i = first; i < n; ++i) {
    const double a = c.knot[i], b = c.knot[i + 1];
    if (a == b)
      continue;
    // Include every nonempty knot span, including features smaller than one
    // uniform tessellation step.
    const auto fraction =
        nurbs::detail::intervalRatio(a, b, c.knot[first], c.knot[n]);
    const int count = std::max(1, int(std::ceil(steps * fraction)));
    for (int j = 0; j < count; ++j)
      append(std::lerp(a, b, double(j) / count));
  }
  append(c.knot[n]);
  return points;
}

triangulation::Loop trimLoop(const X3DNode &contour, const nurbs::SurfaceDef &s,
                             int density) {
  const double u0 = s.uKnot[s.uOrder - 1], v0 = s.vKnot[s.vOrder - 1];
  auto joins = [](triangulation::Point a, triangulation::Point b) {
    constexpr double tolerance = 1e-12;
    return std::abs(a.x - b.x) <= tolerance && std::abs(a.y - b.y) <= tolerance;
  };
  triangulation::Loop loop;
  for (const auto &segment :
       geombounds::getField<MFNode>(contour, "children", {})) {
    if (!segment)
      return {};
    const auto points = trimSegment(*segment, density, s.weightMode);
    if (points.size() < 2)
      return {};
    for (std::size_t i = 0; i < points.size(); ++i) {
      const triangulation::Point p{
          nurbs::detail::intervalRatio(u0, points[i].x, u0, s.uKnot[s.uDim]),
          nurbs::detail::intervalRatio(v0, points[i].y, v0, s.vKnot[s.vDim])};
      if (!std::isfinite(p.x) || !std::isfinite(p.y))
        return {};
      if (i == 0 && !loop.empty()) {
        if (!joins(loop.back(), p))
          return {};
      } else if (loop.empty() || loop.back() != p) {
        loop.push_back(p);
      }
    }
  }
  if (loop.size() < 4 || !joins(loop.front(), loop.back()))
    return {};
  loop.pop_back();
  return loop;
}

long double trimArea(const triangulation::Loop &loop) {
  long double area = 0;
  const auto origin = loop.front();
  for (std::size_t i = 2; i < loop.size(); ++i) {
    const auto a = loop[i - 1], b = loop[i];
    area += (static_cast<long double>(a.x) - origin.x) *
                (static_cast<long double>(b.y) - origin.y) -
            (static_cast<long double>(a.y) - origin.y) *
                (static_cast<long double>(b.x) - origin.x);
  }
  return area;
}

bool isNurbsSetMember(const X3DNode &geom) {
  const std::string t = geom.nodeTypeName();
  return t == "NurbsPatchSurface" || t == "NurbsTrimmedSurface";
}

void buildNurbsPatch(MeshData &mesh, const X3DNode &geom,
                     const geo::GeoProjection &projection,
                     nurbs::NurbsWeightMode weightMode, int setSegments) {
  using namespace geombounds;
  const auto cp = getNode(geom, "controlPoint");
  if (!cp)
    return;
  auto definition = readSurface(geom, weightMode);
  definition.cp = getPointsLenient(*cp, "point", projection);
  if (!nurbs::detail::hasSurfaceNet(definition))
    return;
  const int uDim = definition.uDim, vDim = definition.vDim;
  const auto s = nurbs::detail::prepareSurface(std::move(definition));
  if (!nurbs::detail::validSurfaceDomain(s))
    return;
  const int uSeg = setSegments > 0 ? setSegments
                                   : nurbs::tessellationToSegments(
                                         getField<SFInt32>(geom, "uTessellation", 0), uDim);
  const int vSeg = setSegments > 0 ? setSegments
                                   : nurbs::tessellationToSegments(
                                         getField<SFInt32>(geom, "vTessellation", 0), vDim);
  std::vector<std::optional<nurbs::SurfaceDef>> textures;
  if (const auto tc = getNode(geom, "texCoord")) {
    if (tc->nodeTypeName() == "MultiTextureCoordinate") {
      for (const auto &child : getField<MFNode>(*tc, "texCoord", {}))
        textures.push_back(child ? textureSurface(*child, s, uDim, vDim)
                                 : std::nullopt);
    } else {
      textures.push_back(textureSurface(*tc, s, uDim, vDim));
    }
  }
  std::vector<triangulation::Loop> loops;
  bool hasOuter = false;
  for (const auto &contour : getField<MFNode>(geom, "trimmingContour", {})) {
    if (!contour || contour->nodeTypeName() != "Contour2D")
      continue;
    auto loop = trimLoop(*contour, s, std::max(uSeg, vSeg));
    if (loop.empty())
      continue;
    const auto area = trimArea(loop);
    if (area == 0)
      continue;
    hasOuter |= area > 0;
    loops.push_back(std::move(loop));
  }

  triangulation::Triangulation domainMesh;
  if (loops.empty()) {
    const auto stride = static_cast<std::uint32_t>(uSeg + 1);
    for (int j = 0; j <= vSeg; ++j)
      for (int i = 0; i <= uSeg; ++i)
        domainMesh.vertices.push_back({double(i) / uSeg, double(j) / vSeg});
    for (int j = 0; j < vSeg; ++j)
      for (int i = 0; i < uSeg; ++i) {
        const auto k = j * stride + i;
        domainMesh.indices.insert(
            domainMesh.indices.end(),
            {k, k + 1, k + stride + 1, k, k + stride + 1, k + stride});
      }
  } else {
    const triangulation::Loop domain{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    domainMesh =
        triangulation::triangulate(domain, loops, !hasOuter, uSeg, vSeg);
  }

  std::vector<nurbs::SurfaceSample> samples;
  samples.reserve(domainMesh.vertices.size());
  for (auto &uv : domainMesh.vertices) {
    uv.x = std::clamp(uv.x, 0.0, 1.0);
    uv.y = std::clamp(uv.y, 0.0, 1.0);
    samples.push_back(nurbs::detail::sampleSurface(s, uv.x, uv.y));
  }

  std::vector<std::uint32_t> sources;
  if (loops.empty()) {
    // Preserve the expanded corners of the regular patch API.
    sources = std::move(domainMesh.indices);
    mesh.indices.resize(sources.size());
    std::iota(mesh.indices.begin(), mesh.indices.end(), 0u);
  } else {
    // Distinct UV corners can project to the same float position. Emit only
    // faces with area in mesh storage, retaining shared indices and UV seams.
    constexpr auto unused = std::numeric_limits<std::uint32_t>::max();
    std::vector<std::uint32_t> remap(samples.size(), unused);
    for (std::size_t i = 0; i < domainMesh.indices.size(); i += 3) {
      const auto a = domainMesh.indices[i], b = domainMesh.indices[i + 1],
                 c = domainMesh.indices[i + 2];
      if (mesh_detail::triangleAreaVector(samples[a].p, samples[b].p,
                                          samples[c].p) == SFVec3d{})
        continue;
      for (auto index : {a, b, c}) {
        if (remap[index] == unused) {
          remap[index] = static_cast<std::uint32_t>(sources.size());
          sources.push_back(index);
        }
        mesh.indices.push_back(remap[index]);
      }
    }
  }
  for (auto index : sources) {
    mesh.positions.push_back(samples[index].p);
    mesh.normals.push_back(samples[index].n);
    mesh.texcoords.push_back(samples[index].uv);
  }
  for (const auto &texture : textures) {
    auto &set = mesh.texcoordSets.emplace_back();
    if (!texture) {
      set = mesh.texcoords;
      continue;
    }
    std::vector<SFVec2f> uvSamples;
    uvSamples.reserve(samples.size());
    for (auto [u, v] : domainMesh.vertices) {
      const auto p = nurbs::detail::sampleSurface(*texture, u, v).p;
      uvSamples.push_back({p.x, p.y});
    }
    set.reserve(sources.size());
    for (auto index : sources)
      set.push_back(uvSamples[index]);
  }
  if (!textures.empty())
    mesh.texcoords = mesh.texcoordSets.front();
  mesh.topology = Topology::Triangles;
  mesh.hasNormals = !mesh.indices.empty();
}

// Emit a row-major (rows x cols) position grid as a triangle mesh with
// per-vertex normals from central differences and unit-square texcoords. The
// cell winding follows (du x dv). ccw controls the front face and normal.
void emitSurfaceGrid(MeshData &m, const std::vector<SFVec3f> &grid, int rows,
                     int cols) {
  if (rows < 2 || cols < 2 || (int)grid.size() < rows * cols) return;
  auto at = [&](int r, int c) -> const SFVec3f & {
    return grid[(std::size_t)r * cols + c];
  };
  std::vector<SFVec3f> normals(grid.size());
  for (int r = 0; r < rows; ++r)
    for (int c = 0; c < cols; ++c) {
      const SFVec3f &pl = at(r, c > 0 ? c - 1 : c);
      const SFVec3f &pr = at(r, c + 1 < cols ? c + 1 : c);
      const SFVec3f &pd = at(r > 0 ? r - 1 : r, c);
      const SFVec3f &pu = at(r + 1 < rows ? r + 1 : r, c);
      const SFVec3f du{pr.x - pl.x, pr.y - pl.y, pr.z - pl.z};
      const SFVec3f dv{pu.x - pd.x, pu.y - pd.y, pu.z - pd.z};
      SFVec3f nrm{du.y * dv.z - du.z * dv.y, du.z * dv.x - du.x * dv.z,
                  du.x * dv.y - du.y * dv.x};
      const float l = std::sqrt(nrm.x * nrm.x + nrm.y * nrm.y + nrm.z * nrm.z);
      if (l > 1e-20f) {
        const float scale = (m.ccw ? 1.0f : -1.0f) / l;
        nrm.x *= scale;
        nrm.y *= scale;
        nrm.z *= scale;
      }
      normals[(std::size_t)r * cols + c] = nrm;
    }
  auto push = [&](int r, int c) {
    m.positions.push_back(at(r, c));
    m.normals.push_back(normals[(std::size_t)r * cols + c]);
    m.texcoords.push_back(
        SFVec2f{(float)c / (float)(cols - 1), (float)r / (float)(rows - 1)});
  };
  for (int r = 0; r + 1 < rows; ++r)
    for (int c = 0; c + 1 < cols; ++c) {
      push(r, c); push(r, c + 1); push(r + 1, c + 1);
      push(r, c); push(r + 1, c + 1); push(r + 1, c);
    }
  m.indices.resize(m.positions.size());
  for (std::uint32_t k = 0; k < m.indices.size(); ++k) m.indices[k] = k;
  m.topology = Topology::Triangles;
  m.hasNormals = true;
}

} // namespace

bool recognizedGeometryType(const std::string &t) {
  return
      // analytic primitives (no coord node)
      t == "ElevationGrid" || t == "GeoElevationGrid" || t == "Box" ||
      t == "Sphere" || t == "Cone" || t == "Cylinder" || t == "Extrusion" ||
      // Text (glyph-quad mesh via the font-metrics seam)
      t == "Text" ||
      // coord-fed indexed / strip / fan / quad sets
      t == "IndexedFaceSet" || t == "IndexedTriangleSet" ||
      t == "TriangleSet" || t == "IndexedTriangleFanSet" ||
      t == "IndexedTriangleStripSet" || t == "IndexedQuadSet" ||
      t == "TriangleFanSet" || t == "TriangleStripSet" || t == "QuadSet" ||
      // line/point sets (Topology::Lines / Topology::Points; always unlit)
      t == "IndexedLineSet" || t == "LineSet" || t == "PointSet" ||
      // NURBS: curve -> Lines, surfaces -> Triangles
      t == "NurbsCurve" || t == "NurbsPatchSurface" || t == "NurbsTrimmedSurface" ||
      t == "NurbsSweptSurface" || t == "NurbsSwungSurface" ||
      // Geometry2D (§14): XY-plane primitives tessellated by buildGeometry2D
      t == "Arc2D" || t == "ArcClose2D" || t == "Circle2D" || t == "Disk2D" ||
      t == "Polyline2D" || t == "Polypoint2D" || t == "Rectangle2D" ||
      t == "TriangleSet2D" ||
      // X3D 4.1 GaussianSplats: a child node, not a geometry; its splats are
      // a point mesh carrying MeshData::splats (Splats.hpp)
      t == "GaussianSplats" ||
      // §41 volume data nodes: child nodes whose mesh is the box of their
      // dimensions (RenderItem::volume carries the volume itself)
      t == "VolumeData" || t == "IsoSurfaceVolumeData" || t == "SegmentedVolumeData";
}

namespace {
// §24.4.3: one FogCoordinate depth per source vertex — the Coordinate point
// for the composed, line and point sets, the height-grid vertex for
// ElevationGrid — repeated onto each emitted corner. A short list repeats its
// last value; depths are clamped to the field's [0,1] range.
void applyFogCoordinate(const X3DNode &geom, MeshData &mesh) {
  const auto fog = geombounds::getNode(geom, "fogCoord");
  if (!fog || fog->nodeTypeName() != "FogCoordinate")
    return;
  const auto depth = geombounds::getField<MFFloat>(*fog, "depth", {});
  const auto &source = dynamic_cast<const x3d::nodes::ElevationGrid *>(&geom) != nullptr ? mesh.latticeIndex
                                                               : mesh.sourceCoordIndex;
  if (depth.empty() || mesh.positions.empty() || source.size() != mesh.positions.size())
    return;
  mesh.fogDepths.resize(mesh.positions.size());
  for (std::size_t i = 0; i < source.size(); ++i)
    mesh.fogDepths[i] =
        std::clamp(depth[std::min<std::size_t>(source[i], depth.size() - 1)], 0.0f, 1.0f);
}
} // namespace

namespace {
// X3D 4.1 GaussianSplats -> a point mesh carrying SplatData. The splat count
// is the shortest of positions, scales, orientations, opacities and the
// degree-0 coefficients (extra values are ignored); a higher degree is used
// when it and every lower degree have all their coefficients for each splat.
void buildGaussianSplats(const x3d::nodes::GaussianSplats &g, MeshData &mesh) {
  const auto &positions = g.getPositions();
  const auto &scales = g.getScales();
  const auto &orientations = g.getOrientations();
  const auto &opacities = g.getOpacities();
  const std::vector<const MFVec3f *> coefs = {
      &g.getSphericalHarmonicsDegree0Coef0(),
      &g.getSphericalHarmonicsDegree1Coef0(), &g.getSphericalHarmonicsDegree1Coef1(),
      &g.getSphericalHarmonicsDegree1Coef2(),
      &g.getSphericalHarmonicsDegree2Coef0(), &g.getSphericalHarmonicsDegree2Coef1(),
      &g.getSphericalHarmonicsDegree2Coef2(), &g.getSphericalHarmonicsDegree2Coef3(),
      &g.getSphericalHarmonicsDegree2Coef4(),
      &g.getSphericalHarmonicsDegree3Coef0(), &g.getSphericalHarmonicsDegree3Coef1(),
      &g.getSphericalHarmonicsDegree3Coef2(), &g.getSphericalHarmonicsDegree3Coef3(),
      &g.getSphericalHarmonicsDegree3Coef4(), &g.getSphericalHarmonicsDegree3Coef5(),
      &g.getSphericalHarmonicsDegree3Coef6()};
  const std::size_t n = std::min({positions.size(), scales.size(), orientations.size(),
                                  opacities.size(), coefs[0]->size()});
  mesh.topology = Topology::Points;
  mesh.solid = false;
  if (n == 0) return;
  SplatData s;
  for (int degree = 1; degree <= 3; ++degree) {
    bool full = true;
    for (int k = degree * degree; k < (degree + 1) * (degree + 1); ++k)
      full = full && coefs[k]->size() >= n;
    if (!full) break;
    s.shDegree = degree;
  }
  s.linearColor = g.getColorSpace() == ColorSpaceChoices::LIN_REC709_DISPLAY;
  const std::size_t per = s.coefficientsPerSplat();
  s.scales.reserve(n);
  s.rotations.reserve(n);
  s.opacities.reserve(n);
  s.sh.reserve(n * per);
  mesh.positions.reserve(n);
  mesh.colors.reserve(n);
  mesh.indices.reserve(n);
  for (std::size_t i = 0; i < n; ++i) {
    const SFVec3f sc = scales[i];
    s.scales.push_back({std::max(sc.x, 0.0f), std::max(sc.y, 0.0f), std::max(sc.z, 0.0f)});
    const SFQuaternion q = orientations[i];
    const double len = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    s.rotations.push_back(len > 0 ? SFVec4f{static_cast<float>(q.x / len),
                                            static_cast<float>(q.y / len),
                                            static_cast<float>(q.z / len),
                                            static_cast<float>(q.w / len)}
                                  : SFVec4f{0, 0, 0, 1});
    s.opacities.push_back(std::clamp(opacities[i], 0.0f, 1.0f));
    for (std::size_t k = 0; k < per; ++k) s.sh.push_back((*coefs[k])[i]);
    mesh.positions.push_back(positions[i]);
    mesh.indices.push_back(static_cast<std::uint32_t>(i));
    const SFVec3f dc = (*coefs[0])[i];
    constexpr float kY00 = 0.2820947917738781f;
    mesh.colors.push_back({std::clamp(dc.x * kY00 + 0.5f, 0.0f, 1.0f),
                           std::clamp(dc.y * kY00 + 0.5f, 0.0f, 1.0f),
                           std::clamp(dc.z * kY00 + 0.5f, 0.0f, 1.0f), s.opacities.back()});
  }
  mesh.hasColors = true;
  mesh.colorsHaveAlpha = true; // each splat's opacity
  mesh.splats = std::move(s);
}
} // namespace

static MeshData buildLocalMeshUnfogged(const X3DNode *geom,
                                       const geo::GeoProjection &projection,
                                       const MeshBuildOptions &opt, bool *recognized,
                                       float *pendingCrease);

int nurbsSetSegments(const X3DNode &set) {
  if (set.nodeTypeName() != "NurbsSet") return 0;
  int widest = 0;
  for (const auto &member : geombounds::getField<MFNode>(set, "geometry", {})) {
    if (!member || !isNurbsSetMember(*member)) continue;
    const int uDim = geombounds::getField<SFInt32>(*member, "uDimension", 0);
    const int vDim = geombounds::getField<SFInt32>(*member, "vDimension", 0);
    widest = std::max({widest,
                       nurbs::tessellationToSegments(
                           geombounds::getField<SFInt32>(*member, "uTessellation", 0), uDim),
                       nurbs::tessellationToSegments(
                           geombounds::getField<SFInt32>(*member, "vTessellation", 0), vDim)});
  }
  if (widest == 0) return 0;
  float scale = geombounds::getField<float>(set, "tessellationScale", 1.0f);
  if (!std::isfinite(scale) || scale <= 0.0f) scale = 1.0f;
  const double scaled = std::round(static_cast<double>(widest) * scale);
  return static_cast<int>(std::clamp(scaled, 1.0, 1024.0));
}


namespace {
// Positions a lattice or swept geometry would emit (three per triangle), known
// from its fields before tessellation; 0 for every other type.
std::size_t estimatedPositions(const X3DNode &geom) {
  const auto t = geom.nodeTypeName();
  // Saturates instead of wrapping, so a huge grid cannot slip under the cap.
  constexpr std::size_t kMax = std::numeric_limits<std::size_t>::max();
  const auto cells = [](std::size_t a, std::size_t b) {
    if (a < 2 || b < 2) return std::size_t{0};
    if (a - 1 > kMax / 6 / (b - 1)) return kMax;
    return (a - 1) * (b - 1) * 6;
  };
  if (t == "ElevationGrid" || t == "GeoElevationGrid")
    return cells(static_cast<std::size_t>(std::max(0, geombounds::getField<int>(geom, "xDimension", 0))),
                 static_cast<std::size_t>(std::max(0, geombounds::getField<int>(geom, "zDimension", 0))));
  if (t == "Extrusion") {
    const auto spine = geombounds::getField<std::vector<SFVec3f>>(geom, "spine", {}).size();
    const auto section =
        geombounds::getField<std::vector<SFVec2f>>(geom, "crossSection", {}).size();
    const std::size_t sides = cells(spine, section), caps = 2 * section * 3;
    return sides > kMax - caps ? kMax : sides + caps; // sides plus both caps
  }
  return 0;
}
} // namespace

MeshData buildLocalMesh(const X3DNode *geom, const geo::GeoProjection &projection,
                        const MeshBuildOptions &opt,
                        bool *recognized) {
  return mesh_detail::buildMesh(geom, projection, opt, recognized, nullptr);
}

MeshData mesh_detail::buildMesh(const X3DNode *geom, const geo::GeoProjection &projection,
                                const MeshBuildOptions &opt, bool *recognized, float *pendingCrease) {
  if (pendingCrease) *pendingCrease = 0.0f;
  if (geom && estimatedPositions(*geom) > opt.maxMeshVertices) {
    if (recognized) *recognized = true;
    MeshData dropped;
    dropped.droppedForSize = true;
    return dropped;
  }
  MeshData mesh = buildLocalMeshUnfogged(geom, projection, opt, recognized, pendingCrease);
  if (mesh.positions.size() > opt.maxMeshVertices) {
    MeshData dropped;
    dropped.droppedForSize = true;
    return dropped;
  }
  if (geom) {
    applyFogCoordinate(*geom, mesh);
    if (mesh.hasColors && !mesh.splats)
      if (auto color = geombounds::getNode(*geom, "color"))
        mesh.colorsHaveAlpha = color->nodeTypeName() == "ColorRGBA";
  }
  return mesh;
}

namespace {
SFColorRGBA cornerColor(const mesh_detail::AttrResolvers &attrs, const mesh_detail::Corner &corner) {
  const int index = mesh_detail::AttrResolvers::pickIndex(attrs.colors, attrs.colorIndex,
                                                         attrs.colorPerVertex, corner);
  return index < 0 ? SFColorRGBA{1, 1, 1, 1} : attrs.colors[index];
}

// Append whole runs of expanded corners. Reuse the source index buffer for
// the identity indices once the original coordinates have been recorded.
struct TriangleBatch {
  static constexpr std::size_t capacity = 64 * 3;
  std::array<SFVec3f, capacity> positions, normals;
  std::array<std::uint32_t, capacity> source;
  std::size_t count = 0;

  void flush(MeshData &mesh) {
    if (count == 0) return;
    mesh.positions.insert(mesh.positions.end(), positions.begin(), positions.begin() + count);
    mesh.normals.insert(mesh.normals.end(), normals.begin(), normals.begin() + count);
    mesh.sourceCoordIndex.insert(mesh.sourceCoordIndex.end(), source.begin(), source.begin() + count);
    std::iota(source.begin(), source.begin() + count, static_cast<std::uint32_t>(mesh.indices.size()));
    mesh.indices.insert(mesh.indices.end(), source.begin(), source.begin() + count);
    count = 0;
  }
};

// Already triangulated IndexedFaceSets need no polygon scratch space.
// Validate every face before reserving, including a possible unterminated
// final triangle. Other index layouts use the polygon path below.
bool emitTriangleList(MeshData &mesh, std::span<const SFVec3f> points,
                      std::span<const int> idx, const mesh_detail::AttrResolvers &attrs,
                      std::size_t limit, bool deferNormals) {
  using namespace mesh_detail;
  if (attrs.hasNormal || attrs.hasTangent || attrs.hasTexCoord ||
      !attrs.vertexAttributes.empty() || (idx.size() % 4 != 0 && idx.size() % 4 != 3))
    return false;
  for (std::size_t p = 0; p < idx.size(); p += 4) {
    for (std::size_t k = 0; k < 3; ++k)
      if (static_cast<std::size_t>(idx[p + k]) >= points.size()) return false;
    if (p + 3 < idx.size() && idx[p + 3] >= 0) return false;
  }

  const std::size_t count = (idx.size() + 1) / 4 * 3;
  if (count > limit) {
    mesh = {};
    mesh.droppedForSize = true;
    return true;
  }
  mesh.positions.reserve(count);
  if (!deferNormals) mesh.normals.reserve(count);
  mesh.sourceCoordIndex.reserve(count);
  mesh.indices.resize(count);
  std::iota(mesh.indices.begin(), mesh.indices.end(), 0u);
  for (std::size_t p = 0; p < idx.size(); p += 4) {
    const auto &a = points[idx[p]], &b = points[idx[p + 1]], &c = points[idx[p + 2]];
    mesh.positions.push_back(a);
    mesh.positions.push_back(b);
    mesh.positions.push_back(c);
    if (!deferNormals) {
      const auto n = flatNormal(mesh, faceNormal(a, b, c));
      mesh.normals.push_back(n);
      mesh.normals.push_back(n);
      mesh.normals.push_back(n);
    }
    for (std::size_t k = 0; k < 3; ++k)
      mesh.sourceCoordIndex.push_back(static_cast<std::uint32_t>(idx[p + k]));
  }
  if (attrs.hasColor) {
    mesh.colors.reserve(count);
    for (std::size_t p = 0; p < idx.size(); p += 4) {
      for (std::size_t k = 0; k < 3; ++k) {
        const Corner cr{idx[p + k], static_cast<int>(p + k), static_cast<int>(p / 4)};
        mesh.colors.push_back(cornerColor(attrs, cr));
      }
    }
  }
  return true;
}
} // namespace

static MeshData buildLocalMeshUnfogged(const X3DNode *geom,
                                       const geo::GeoProjection &projection,
                                       const MeshBuildOptions &opt, bool *recognized,
                                       float *pendingCrease) {
  using namespace mesh_detail;
  buildLocalMeshCalls_.fetch_add(1, std::memory_order_relaxed);
  MeshData mesh;
  if (recognized)
    *recognized = false;
  if (!geom)
    return mesh;

  const std::string t = geom->nodeTypeName();
  if (recognized)
    *recognized = recognizedGeometryType(t);

  // ccw / solid carried verbatim (X3DComposedGeometryNode defaults true).
  mesh.ccw = geombounds::getField<SFBool>(*geom, "ccw", true);
  mesh.solid = geombounds::getField<SFBool>(*geom, "solid", true);

  if (const auto *splats = dynamic_cast<const x3d::nodes::GaussianSplats *>(geom)) {
    buildGaussianSplats(*splats, mesh);
    return mesh;
  }
  if (dynamic_cast<const x3d::nodes::X3DVolumeDataNode *>(geom) != nullptr) {
    // §41.2.1: the volume's bounding box, centred on the local origin.
    tessellateBox(mesh, geombounds::getField<SFVec3f>(*geom, "dimensions", SFVec3f{1, 1, 1}));
    mesh.hasNormals = !mesh.normals.empty();
    return mesh;
  }
  if (t == "NurbsCurve") {
    auto cpNode = geombounds::getNode(*geom, "controlPoint");
    if (!cpNode)
      return mesh; // recognized, empty
    nurbs::CurveDef c;
    c.cp = geombounds::getPointsLenient(*cpNode, "point", projection);
    c.w = geombounds::getField<std::vector<double>>(*geom, "weight", {});
    c.knot = geombounds::getField<std::vector<double>>(*geom, "knot", {});
    c.order = geombounds::getField<SFInt32>(*geom, "order", 3);
    c.closed = geombounds::getField<SFBool>(*geom, "closed", false);
    c.weightMode = opt.nurbsWeightMode;

    if ((int)c.cp.size() < c.order)
      return mesh; // recognized, empty
    int segs = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*geom, "tessellation", 0),
        (int)c.cp.size());
    auto pts = nurbs::tessellateCurve(c, segs);
    if (pts.size() < 2)
      return mesh;
    for (std::size_t k = 0; k + 1 < pts.size(); ++k) {
      mesh.positions.push_back(pts[k]);
      mesh.positions.push_back(pts[k + 1]);
    }
    mesh.indices.resize(mesh.positions.size());
    for (std::uint32_t i = 0; i < mesh.indices.size(); ++i)
      mesh.indices[i] = i;
    mesh.topology = Topology::Lines;
    mesh.solid = false;
    return mesh;
  }

  if (t == "NurbsPatchSurface" || t == "NurbsTrimmedSurface") {
    buildNurbsPatch(mesh, *geom, projection, opt.nurbsWeightMode,
                    opt.nurbsSet ? nurbsSetSegments(*opt.nurbsSet) : 0);
    return mesh;
  }

  if (t == "NurbsSweptSurface") {
    auto crossNode = geombounds::getNode(*geom, "crossSectionCurve");
    auto trajNode = geombounds::getNode(*geom, "trajectoryCurve");
    if (!crossNode || !trajNode)
      return mesh; // recognized, empty
    nurbs::Curve2DDef cs = readControlCurve2D(*crossNode);
    cs.weightMode = opt.nurbsWeightMode;
    nurbs::CurveDef tj = readTrajectoryCurve3D(*trajNode, projection);
    tj.weightMode = opt.nurbsWeightMode;
    if ((int)cs.cp.size() < cs.order || (int)tj.cp.size() < tj.order)
      return mesh; // recognized, empty
    int cSeg = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*crossNode, "tessellation", 0),
        (int)cs.cp.size());
    int tSeg = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*trajNode, "tessellation", 0),
        (int)tj.cp.size());
    auto cross = nurbs::tessellateCurve2D(cs, cSeg);
    auto traj = nurbs::tessellateCurve(tj, tSeg);
    if (cross.size() < 2 || traj.size() < 2)
      return mesh;
    // §27.4.10: the NURBS equivalent of Extrusion. The tessellated cross
    // section is placed in the Extrusion SCP of each trajectory point (§13.3.5),
    // so the frame is continuous along any trajectory. ccw reverses the
    // normals as it does for Extrusion; the surface is smooth.
    tessellateExtrusion(mesh, cross, traj, {}, {}, /*beginCap=*/false,
                        /*endCap=*/false, /*convex=*/true, mesh.ccw,
                        /*creaseAngle=*/3.14159265358979323846f,
                        /*genTexCoords=*/true);
    mesh.hasNormals = !mesh.normals.empty();
    return mesh;
  }

  if (t == "NurbsSwungSurface") {
    auto profNode = geombounds::getNode(*geom, "profileCurve");
    auto trajNode = geombounds::getNode(*geom, "trajectoryCurve");
    if (!profNode || !trajNode)
      return mesh; // recognized, empty
    nurbs::Curve2DDef pf = readControlCurve2D(*profNode);
    pf.weightMode = opt.nurbsWeightMode;
    nurbs::Curve2DDef tj = readControlCurve2D(*trajNode);
    tj.weightMode = opt.nurbsWeightMode;
    if ((int)pf.cp.size() < pf.order || (int)tj.cp.size() < tj.order)
      return mesh; // recognized, empty
    int pSeg = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*profNode, "tessellation", 0),
        (int)pf.cp.size());
    int tSeg = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*trajNode, "tessellation", 0),
        (int)tj.cp.size());
    auto prof = nurbs::tessellateCurve2D(pf, pSeg);
    auto traj = nurbs::tessellateCurve2D(tj, tSeg);
    if (prof.size() < 2 || traj.size() < 2)
      return mesh;
    emitSurfaceGrid(mesh, nurbs::swungSurfaceGrid(prof, traj),
                    (int)prof.size(), (int)traj.size());
    return mesh;
  }

  // Text carries no coord node — its glyph-quad mesh is synthesized
  // from the §15 layout engine + the embedder's FontMetrics seam (held on opt).
  // The Text node's outputOnly fields (textBounds/lineBounds/origin) are set by
  // the SceneExtractor (it owns the non-const node); buildLocalMesh produces
  // only the geometry here. Returns isGlyphMesh=true, two-sided.
  if (t == "Text") {
    return buildTextMesh(*geom, opt.fontMetrics, nullptr, nullptr, opt.fontShaper);
  }

  // ElevationGrid is special: it carries no coord node — positions are
  // synthesized from the height grid. Handle it before the coord guard, with
  // its own funnel that pushes synthesized vertices (+ flat normals).
  if (t == "ElevationGrid") {
    int xd = geombounds::getField<int>(*geom, "xDimension", 0);
    int zd = geombounds::getField<int>(*geom, "zDimension", 0);
    const float xs = geombounds::getField<float>(*geom, "xSpacing", 1.0f);
    const float zs = geombounds::getField<float>(*geom, "zSpacing", 1.0f);
    const auto h =
        geombounds::getField<std::vector<float>>(*geom, "height", {});
    // Some conformance scenes (ConformanceNist ElevationGrid/test_{x,z}Spacing)
    // author only one dimension and leave the other at its 0 default, relying
    // on the renderer to infer it from height.size(). Both are required per
    // spec, but the NIST reference renders expect the inference, so derive the
    // missing dimension from the height array when it divides evenly. An
    // authored dimension of 1 is a grid with no quadrilaterals and stays so.
    const std::size_t hn = h.size();
    if (zd == 0 && xd >= 2 && hn > 0 && hn % static_cast<std::size_t>(xd) == 0)
      zd = static_cast<int>(hn / static_cast<std::size_t>(xd));
    else if (xd == 0 && zd >= 2 && hn > 0 &&
             hn % static_cast<std::size_t>(zd) == 0)
      xd = static_cast<int>(hn / static_cast<std::size_t>(zd));
    if (xd >= 2 && zd >= 2 &&
        static_cast<std::size_t>(xd) * static_cast<std::size_t>(zd) <=
            h.size()) {
      // Inferred dimensions also have to fit the expansion budget.
      if (static_cast<std::size_t>(xd - 1) > opt.maxMeshVertices / 6 / (zd - 1)) {
        MeshData dropped;
        dropped.droppedForSize = true;
        return dropped;
      }
      // Lattice-index-retaining emission. Synthesize each lattice vertex
      // (col=i, row=j) from height + spacing; the shared emitter records the
      // (row*xDim+col) source id per expanded corner (for crease-angle smoothing).
      const float crease =
          geombounds::getField<float>(*geom, "creaseAngle", 0.0f);
      // resolve authored color/normal + colorPerVertex/normalPerVertex
      // (ElevationGrid is a grid node, not composed: no *Index fields).
      const AttrResolvers attrs = buildAttrs(*geom);
      const std::size_t corners = static_cast<std::size_t>(xd - 1) * (zd - 1) * 6;
      reserveLatticeCorners(mesh, corners);
      if (attrs.hasColor)
        mesh.colors.reserve(corners);
      emitHeightGrid(
          mesh, xd, zd,
          [&](int i, int j) {
            return SFVec3f{static_cast<float>(i) * xs,
                           h[static_cast<std::size_t>(j) * xd + i],
                           static_cast<float>(j) * zs};
          },
          crease, mesh.ccw, &attrs);
      // default (implicit) grid texcoords. An authored TextureCoordinate
      // always wins (resolved per lattice vertex, lid = j*xDim+i); only when
      // texCoord is NULL do we generate the normative s=i/(xDim-1),
      // t=j/(zDim-1) grid parameterization. Either path leaves texcoords
      // parallel to positions.
      resolveGridTextureSets(mesh, attrs, xd, zd);
    }
    return mesh;
  }

  // §25.3.2 GeoElevationGrid: convert the geographic lattice through GeoOrigin.
  if (t == "GeoElevationGrid") {
    // exact reflected field types (GeoElevationGrid stores SFInt32/SFDouble/
    // MFDouble/SFVec3d/SFFloat); getField returns the default on a type
    // mismatch, so requesting the wrong T would silently zero the grid.
    const int xd = geombounds::getField<int>(*geom, "xDimension", 0);
    const int zd = geombounds::getField<int>(*geom, "zDimension", 0);
    const float yScale = geombounds::getField<float>(*geom, "yScale", 1.0f);
    const auto h =
        geombounds::getField<std::vector<double>>(*geom, "height", {});
    if (xd >= 2 && zd >= 2 &&
        static_cast<std::size_t>(xd) * static_cast<std::size_t>(zd) <=
            h.size()) {
      // GeoElevationGrid stores creaseAngle as SFDouble (not SFFloat).
      const float crease = static_cast<float>(
          geombounds::getField<double>(*geom, "creaseAngle", 0.0));

      // same authored color/normal resolution as ElevationGrid (the
      // shared emitHeightGrid honors colorPerVertex/normalPerVertex).
      const AttrResolvers attrs = buildAttrs(*geom);
      emitHeightGrid(
          mesh, xd, zd,
          [&](int i, int j) -> SFVec3f {
            const double elev = h[static_cast<std::size_t>(j) * xd + i] * yScale;
            SFVec3f world{};
            geo::toWorld(*geom, geo::gridCoordinate(*geom, i, j, elev), world,
                         projection);
            return world;
          },
          crease, mesh.ccw, &attrs, true); // §25.3.2: rows advance north (local −Z).
      // §25.3.2 refers Normal to ElevationGrid: supplied vectors use the
      // geographic lattice's local tangent axes, rotated at their vertex/cell.
      if (attrs.hasNormal) {
        for (std::size_t corner = 0; corner < mesh.normals.size(); ++corner) {
          const int lattice = static_cast<int>(mesh.latticeIndex[corner]);
          const int i = lattice % xd, j = lattice / xd;
          const int cell = static_cast<int>(corner / 6);
          const int ni = attrs.normalPerVertex ? i : cell % (xd - 1);
          const int nj = attrs.normalPerVertex ? j : cell / (xd - 1);
          const double elev = h[static_cast<std::size_t>(nj) * xd + ni] * yScale;
          Mat4 frame;
          if (geo::tangentFrameOf(*geom, geo::gridCoordinate(*geom, ni, nj, elev),
                                  frame, projection))
            mesh.normals[corner] = frame.transformDirection(mesh.normals[corner]);
        }
      }

      // default (implicit) grid texcoords — same parameterization as
      // ElevationGrid (s=i/(xDim-1), t=j/(zDim-1)); an authored
      // TextureCoordinate always wins, resolved per lattice vertex via
      // latticeIndex.
      resolveGridTextureSets(mesh, attrs, xd, zd);
    }
    return mesh;
  }

  // Analytic primitives — no coord node; tessellated parametrically with
  // CCW outward winding + outward per-corner normals (compose under the same
  // cull rule as composed meshes). Dispatched before the coord guard.
  if (t == "Box") {
    const SFVec3f size =
        geombounds::getField<SFVec3f>(*geom, "size", SFVec3f{2.0f, 2.0f, 2.0f});
    tessellateBox(mesh, size);
    mesh.hasNormals = !mesh.normals.empty();
    return mesh;
  }
  if (t == "Sphere") {
    const float radius = geombounds::getField<SFFloat>(*geom, "radius", 1.0f);
    tessellateSphere(mesh, radius, opt.sphereRings, opt.sphereSegments);
    mesh.hasNormals = !mesh.normals.empty();
    return mesh;
  }
  if (t == "Cone") {
    const float br = geombounds::getField<SFFloat>(*geom, "bottomRadius", 1.0f);
    const float h = geombounds::getField<SFFloat>(*geom, "height", 2.0f);
    const bool side = geombounds::getField<SFBool>(*geom, "side", true);
    const bool bottom = geombounds::getField<SFBool>(*geom, "bottom", true);
    tessellateCone(mesh, br, h, opt.radialSlices, side, bottom);
    mesh.hasNormals = !mesh.normals.empty();
    return mesh;
  }
  if (t == "Cylinder") {
    const float radius = geombounds::getField<SFFloat>(*geom, "radius", 1.0f);
    const float h = geombounds::getField<SFFloat>(*geom, "height", 2.0f);
    const bool side = geombounds::getField<SFBool>(*geom, "side", true);
    const bool top = geombounds::getField<SFBool>(*geom, "top", true);
    const bool bottom = geombounds::getField<SFBool>(*geom, "bottom", true);
    tessellateCylinder(mesh, radius, h, opt.radialSlices, side, top, bottom);
    mesh.hasNormals = !mesh.normals.empty();
    return mesh;
  }

  // Extrusion — no coord node; swept solid. Dispatched before the coord
  // guard. Reads crossSection/spine/orientation/scale/beginCap/endCap/ccw,
  // builds the Spine-aligned Cross-section frame and emits side walls + caps in
  // Source lattice indices retain adjacency for crease-angle smoothing.
  if (t == "Extrusion") {
    // X3D spec defaults: crossSection = unit square (closed), spine =
    // origin+up. The generated binding carries these full multi-point
    // defaults, so an unauthored field already arrives complete; the .empty()
    // fallback stays as a safety net. An authored degenerate (1-point)
    // crossSection/spine is left as-is so tessellateExtrusion's ns>=2/nc>=2
    // guard culls it (the documented
    // "< 2 spine points => empty" contract).
    std::vector<SFVec2f> crossSection =
        geombounds::getField<std::vector<SFVec2f>>(*geom, "crossSection", {});
    if (crossSection.empty())
      crossSection = {{1, 1}, {1, -1}, {-1, -1}, {-1, 1}, {1, 1}};
    std::vector<SFVec3f> spine =
        geombounds::getField<std::vector<SFVec3f>>(*geom, "spine", {});
    if (spine.empty())
      spine = {{0, 0, 0}, {0, 1, 0}};
    const auto orientation =
        geombounds::getField<std::vector<SFRotation>>(*geom, "orientation", {});
    const auto scale =
        geombounds::getField<std::vector<SFVec2f>>(*geom, "scale", {});
    const bool beginCap = geombounds::getField<SFBool>(*geom, "beginCap", true);
    const bool endCap = geombounds::getField<SFBool>(*geom, "endCap", true);
    const bool convex = geombounds::getField<SFBool>(*geom, "convex", true);
    const float crease =
        geombounds::getField<float>(*geom, "creaseAngle", 0.0f);
    // default (implicit) texcoords: Extrusion has no authored
    // TextureCoordinate field (texcoords are implicit-only per the spec), so we
    // always generate the normative side-wall (S around the cross-section by
    // accumulated chord length, T along the spine by accumulated length) + cap
    // (cross-section coords normalized to the cross-section bbox)
    // parameterization, emitted parallel to positions inside
    // tessellateExtrusion.
    tessellateExtrusion(mesh, crossSection, spine, orientation, scale, beginCap,
                        endCap, convex, mesh.ccw, crease, /*genTexCoords=*/true);
    mesh.hasNormals = !mesh.normals.empty();
    return mesh;
  }

  // Geometry2D (§14): no `coord` child, so dispatch before the coord guard.
  if (buildGeometry2D(mesh, *geom, t)) {
    if (mesh.texcoordSets.empty() && !mesh.texcoords.empty())
      mesh.texcoordSets.push_back(mesh.texcoords);
    mesh.hasNormals = !mesh.normals.empty();
    mesh.hasColors = !mesh.colors.empty();
    return mesh;
  }

  auto coord = geombounds::getNode(*geom, "coord");
  if (!coord)
    return mesh;
  // Borrow ordinary float coordinates. Projection, narrowing and H-Anim
  // displacement need a private buffer for the transformed points.
  MFVec3f localPoints;
  const auto *point = findField(*coord, "point");
  const MFVec3f *stored = nullptr;
  if (!opt.hanimCoordOwner && point && point->get && point->type == X3DFieldType::MFVec3f)
    stored = fieldPtr<MFVec3f>(*coord, *point);
  if (!stored) {
    localPoints = geombounds::getPointsLenient(*coord, "point", projection);
    // ISO/IEC 19774-1 §6.6: Segment displacers act in Segment coordinates.
    if (opt.hanimCoordOwner)
      hanim::displaceCoordOwnerPoints(*opt.hanimCoordOwner, *coord, localPoints);
  }
  const auto &pts = stored ? *stored : localPoints;
  if (pts.empty())
    return mesh;

  AttrResolvers attrs = buildAttrs(*geom);
  // §32.4.5–32.4.6: authored quad normals follow the coordinates.
  // normalPerVertex controls the generated normals when no Normal is supplied.
  const bool authoredNormalsPerVertex =
      attrs.normalPerVertex || t == "IndexedQuadSet" || t == "QuadSet";
  // §11.4.7-§11.4.15, §32.4.5 and §32.4.6: the triangle and quad sets ignore
  // colorPerVertex and always apply colours per vertex.
  {
    static const std::array<const char *, 8> perVertexColorSets = {
        "TriangleSet",          "IndexedTriangleSet",
        "TriangleFanSet",       "IndexedTriangleFanSet",
        "TriangleStripSet",     "IndexedTriangleStripSet",
        "QuadSet",              "IndexedQuadSet"};
    if (std::find_if(perVertexColorSets.begin(), perVertexColorSets.end(),
                     [&](const char *s) { return t == s; }) !=
        perVertexColorSets.end())
      attrs.colorPerVertex = true;
  }

  const auto ok = [&](int i) {
    return i >= 0 && i < static_cast<int>(pts.size());
  };
  MFInt32 localIndices;
  const auto indices = [&]() -> std::span<const int> {
    if (const auto *field = findField(*geom, "index"); field && field->get)
      if (const auto *values = fieldPtr<MFInt32>(*geom, *field))
        return *values;
    localIndices = geombounds::getField<MFInt32>(*geom, "index", {});
    return localIndices;
  };
  // fanCount / stripCount / vertexCount partition the implicit coord run.
  // Counts are untrusted: clamp each to the points left and stop at the end of
  // the run, so the running offset cannot overflow and a huge count cannot
  // spin. A negative count contributes no vertices.
  const auto forEachRun = [&](const std::vector<int> &counts, auto &&fn) {
    const auto n = static_cast<long long>(pts.size());
    long long v0 = 0;
    int faceNo = 0;
    for (int c : counts) {
      if (v0 >= n) break;
      const long long run = std::min<long long>(std::max(c, 0), n - v0);
      fn(static_cast<int>(v0), static_cast<int>(run), faceNo++);
      v0 += run;
    }
  };

  // The emitted sourceCoordIndex is also the adjacency key for smoothing.
  std::vector<std::uint32_t> triangleFace; // polygon ordinal for split faces
  const bool trackFaces = !attrs.hasNormal && attrs.normalPerVertex &&
                          (t == "IndexedFaceSet" || t == "IndexedQuadSet");
  const bool hasCornerAttributes = attrs.hasNormal || attrs.hasTangent || attrs.hasColor ||
                                   attrs.hasTexCoord || !attrs.vertexAttributes.empty();
  bool tangentGap = false; // a corner's tangent did not resolve.

  // Each triangle expands to three independent corners. Reserve only for
  // known counts within budget; malformed indices can skip whole triangles.
  const auto reserveTriangles = [&](std::size_t triangles) {
    if (triangles > opt.maxMeshVertices / 3) return;
    const auto corners = triangles * 3;
    mesh.positions.reserve(corners);
    mesh.normals.reserve(corners);
    mesh.indices.reserve(corners);
    mesh.sourceCoordIndex.reserve(corners);
    if (trackFaces) triangleFace.reserve(triangles);
  };
  const auto reserveRuns = [&](const std::vector<int> &counts) {
    std::size_t triangles = 0;
    forEachRun(counts, [&](int, int count, int) {
      if (count > 2) triangles += count - 2;
    });
    reserveTriangles(triangles);
  };
  const auto reserveIndexedRuns = [&](std::span<const int> idx) {
    std::size_t triangles = 0, run = 0;
    for (int i : idx) {
      if (i < 0)
        run = 0;
      else if (!ok(i))
        return;
      else if (++run > 2)
        ++triangles;
    }
    reserveTriangles(triangles);
  };

  TriangleBatch batch;
  const auto addAttributes = [&](const Corner &ca, const Corner &cb,
                                 const Corner &cc, const SFVec3f &flat) {
    if (mesh.vertexAttributes.empty() && !attrs.vertexAttributes.empty()) {
      mesh.vertexAttributes = attrs.vertexAttributes;
      for (auto &attribute : mesh.vertexAttributes)
        attribute.values.clear();
    }
    const Corner corners[] = {ca, cb, cc};
    for (std::size_t ai = 0; ai < attrs.vertexAttributes.size(); ++ai) {
      auto &out = mesh.vertexAttributes[ai].values;
      const auto &src = attrs.vertexAttributeValues[ai];
      const auto components = attrs.vertexAttributes[ai].components;
      for (const Corner &corner : corners) {
        const std::size_t offset = static_cast<std::size_t>(corner.coord) * components;
        if (offset + components <= src.size())
          out.insert(out.end(), src.begin() + offset, src.begin() + offset + components);
        else
          out.insert(out.end(), components, 0.0f);
      }
    }

    if (attrs.hasNormal) {
      // Authored normals fall back to the unflipped face normal for missing corners.
      for (std::size_t k = 0; k < 3; ++k) {
        const int s = AttrResolvers::pickIndex(attrs.normals, attrs.normalIndex,
                                                authoredNormalsPerVertex, corners[k]);
        batch.normals[batch.count + k] = s < 0 ? flat : attrs.normals[s];
        mesh.sourceNormalIndex.push_back(s < 0 ? UINT32_MAX : static_cast<std::uint32_t>(s));
      }
    }

    // Tangents (X3D 4.1): indexed like normals. A corner that does not
    // resolve drops the whole stream, since a partial one has no meaning.
    if (attrs.hasTangent && !tangentGap) {
      for (const Corner &cr : corners) {
        int s = AttrResolvers::pickIndex(attrs.tangents, attrs.normalIndex,
                                         attrs.normalPerVertex, cr);
        if (s < 0) {
          tangentGap = true;
          break;
        }
        mesh.tangents.push_back(attrs.tangents[s]);
      }
    }

    // Colors: per-vertex/per-face Color or ColorRGBA (Color promoted alpha=1).
    if (attrs.hasColor) {
      for (const Corner &corner : corners)
        mesh.colors.push_back(cornerColor(attrs, corner));
    }

    // TexCoords: per-vertex only (texCoordIndex or coordIndex fallback).
    if (attrs.hasTexCoord) {
      const auto appendTriangle = [&]<class Coord>(std::vector<Coord> &dest,
                                                    const std::vector<Coord> &set) {
        for (const Corner *corner : {&ca, &cb, &cc}) {
          const int index = AttrResolvers::pickIndex(set, attrs.texCoordIndex,
                                                     /*perVertex=*/true, *corner);
          dest.push_back(index < 0 ? Coord{} : set[index]);
        }
      };
      appendTriangle(mesh.texcoords, attrs.texcoords);
      if (!attrs.texcoords3.empty())
        appendTriangle(mesh.texcoords3, attrs.texcoords3);
      if (mesh.texcoordSets.empty())
        mesh.texcoordSets.resize(attrs.texcoordSets.size());
      for (std::size_t i = 0; i < attrs.texcoordSets.size(); ++i)
        appendTriangle(mesh.texcoordSets[i], attrs.texcoordSets[i]);
      if (mesh.texcoordSets3.empty())
        mesh.texcoordSets3.resize(attrs.texcoordSets3.size());
      for (std::size_t i = 0; i < attrs.texcoordSets3.size(); ++i)
        if (!attrs.texcoordSets3[i].empty())
          appendTriangle(mesh.texcoordSets3[i], attrs.texcoordSets3[i]);
    }
  };

  // General triangle path. Each Corner carries its coord index, its positional
  // index within the index stream (for *Index / per-vertex order), and the face
  // ordinal (for per-face attributes). Positions are pushed expanded; authored
  // attributes resolved per corner; flat normal computed when no Normal node.
  const auto addTriangle = [&](const Corner &ca, const Corner &cb,
                               const Corner &cc, const SFVec3d *area = nullptr) {
    const SFVec3f &pa = pts[ca.coord];
    const SFVec3f &pb = pts[cb.coord];
    const SFVec3f &pc = pts[cc.coord];
    const auto base = batch.count;
    batch.positions[base] = pa;
    batch.positions[base + 1] = pb;
    batch.positions[base + 2] = pc;
    batch.source[base] = static_cast<std::uint32_t>(ca.coord);
    batch.source[base + 1] = static_cast<std::uint32_t>(cb.coord);
    batch.source[base + 2] = static_cast<std::uint32_t>(cc.coord);
    const auto flat = unitNormal(area ? *area : triangleAreaVector(pa, pb, pc));
    if (hasCornerAttributes) addAttributes(ca, cb, cc, flat);
    if (!attrs.hasNormal) {
      const auto n = flatNormal(mesh, flat);
      std::fill_n(batch.normals.begin() + base, 3, n);
    }
    batch.count += 3;
    if (batch.count == batch.capacity) batch.flush(mesh);
    if (trackFaces)
      triangleFace.push_back(static_cast<std::uint32_t>(ca.face));
  };
  // §32.4.5, §32.4.6: a planar quadrilateral, concave or not, drawn as two
  // triangles split along the diagonal that lies inside it.
  const auto addQuad = [&](const Corner &ca, const Corner &cb, const Corner &cc,
                           const Corner &cd) {
    const SFVec3f &pa = pts[ca.coord], &pb = pts[cb.coord], &pc = pts[cc.coord],
                  &pd = pts[cd.coord];
    const auto abc = triangleAreaVector(pa, pb, pc);
    const auto acd = triangleAreaVector(pa, pc, pd);
    const auto bcd = triangleAreaVector(pb, pc, pd);
    const auto bda = triangleAreaVector(pb, pd, pa);
    const SFVec3d n{abc.x + acd.x, abc.y + acd.y, abc.z + acd.z};
    const auto along = [&](const SFVec3d &v) {
      return v.x * n.x + v.y * n.y + v.z * n.z;
    };
    if (std::min(along(abc), along(acd)) >= std::min(along(bcd), along(bda))) {
      addTriangle(ca, cb, cc, &abc);
      addTriangle(ca, cc, cd, &acd);
    } else {
      addTriangle(cb, cc, cd, &bcd);
      addTriangle(cb, cd, ca, &bda);
    }
  };

  if (t == "IndexedFaceSet") {
    const auto idx =
        geombounds::getField<std::vector<int>>(*geom, "coordIndex", {});
    // the convex field (SFBool, default TRUE). When TRUE we keep the
    // existing naive fan (byte-identical to before). When FALSE a face may be
    // concave, so we ear-clip in its best-fit plane to avoid the fan's
    // inverted/overlapping triangles.
    const bool convex = geombounds::getField<SFBool>(*geom, "convex", true);
    const float crease = trackFaces ? geombounds::getField<float>(*geom, "creaseAngle", 0.0f) : 0.0f;
    const bool triangles = convex && emitTriangleList(mesh, pts, idx, attrs, opt.maxMeshVertices,
                                                      pendingCrease && crease > 0.0f);
    if (!triangles) {
      // A face is a maximal run between -1 separators. `pos` tracks the
      // positional offset within `idx` (so normalIndex/colorIndex/texCoordIndex
      // line up with coordIndex element-for-element). face counts faces (per-face
      // attributes).
      std::vector<Corner> face;
      int faceNo = 0;
      const auto flush = [&] {
        if (convex) {
          for (std::size_t k = 1; k + 1 < face.size(); ++k)
            if (ok(face[0].coord) && ok(face[k].coord) && ok(face[k + 1].coord))
              addTriangle(face[0], face[k], face[k + 1]);
        } else {
          // Gather the in-range corners (preserving order), ear-clip their
          // positions, then emit each ear via addTriangle (which owns
          // normal/ccw/attribute resolution).
          std::vector<Corner> valid;
          std::vector<SFVec3f> poly;
          valid.reserve(face.size());
          poly.reserve(face.size());
          for (const Corner &c : face)
            if (ok(c.coord)) {
              valid.push_back(c);
              poly.push_back(pts[c.coord]);
            }
          for (const auto &tri : earClipPolygon(poly))
            addTriangle(valid[tri[0]], valid[tri[1]], valid[tri[2]]);
        }
        face.clear();
        ++faceNo;
      };
      for (std::size_t p = 0; p < idx.size(); ++p) {
        if (idx[p] < 0)
          flush();
        else
          face.push_back(Corner{idx[p], static_cast<int>(p), faceNo});
      }
      if (face.size() >= 3)
        flush();
      batch.flush(mesh);
    }
    // creaseAngle smoothing — IFS is the only composed set with
    // creaseAngle. Runs only when no Normal node is authored, normalPerVertex
    // is TRUE (FALSE applies one normal to each face, §11.3.2) and
    // creaseAngle>0; keyed on the coord source id so coincident-distinct verts
    // stay distinct, and on the face so a polygon counts once at a vertex
    // however it was triangulated.
    if (crease > 0.0f && !mesh.positions.empty()) {
      if (pendingCrease && triangles)
        *pendingCrease = crease;
      else
        creaseSmoothNormals(mesh, mesh.sourceCoordIndex, crease, triangles ? nullptr : &triangleFace);
    }
  } else if (t == "IndexedTriangleSet") {
    const auto idx = indices();
    if (std::all_of(idx.begin(), idx.end(), ok))
      reserveTriangles(idx.size() / 3);
    int faceNo = 0;
    for (std::size_t i = 0; i + 2 < idx.size(); i += 3, ++faceNo)
      if (ok(idx[i]) && ok(idx[i + 1]) && ok(idx[i + 2]))
        addTriangle(Corner{idx[i], static_cast<int>(i), faceNo},
                    Corner{idx[i + 1], static_cast<int>(i + 1), faceNo},
                    Corner{idx[i + 2], static_cast<int>(i + 2), faceNo});
  } else if (t == "TriangleSet") {
    reserveTriangles(pts.size() / 3);
    int faceNo = 0;
    for (std::size_t i = 0; i + 2 < pts.size(); i += 3, ++faceNo)
      addTriangle(
          Corner{static_cast<int>(i), static_cast<int>(i), faceNo},
          Corner{static_cast<int>(i + 1), static_cast<int>(i + 1), faceNo},
          Corner{static_cast<int>(i + 2), static_cast<int>(i + 2), faceNo});
  } else if (t == "IndexedTriangleFanSet" || t == "IndexedTriangleStripSet") {
    const auto idx = indices();
    reserveIndexedRuns(idx);
    // Each new index after the first two completes a triangle. Keep the
    // original stream offsets for attributes, including skipped triangles.
    const bool fan = t == "IndexedTriangleFanSet";
    std::size_t start = 0;
    int faceNo = 0;
    const auto corner = [&](std::size_t p) {
      return Corner{idx[p], static_cast<int>(p), faceNo};
    };
    for (std::size_t p = 0; p < idx.size(); ++p) {
      if (idx[p] < 0) {
        if (p != start) ++faceNo; // One normal per nonempty run.
        start = p + 1;
        continue;
      }
      if (p - start < 2) continue;
      const auto a = corner(fan ? start : p - 2);
      auto b = corner(p - 1), c = corner(p);
      if (!fan && ((p - start) & 1))
        std::swap(b, c); // Winding flip on odd strip triangles.
      if (ok(a.coord) && ok(b.coord) && ok(c.coord))
        addTriangle(a, b, c);
    }
  } else if (t == "IndexedQuadSet") {
    const auto idx = indices();
    if (std::all_of(idx.begin(), idx.end(), ok))
      reserveTriangles(idx.size() / 4 * 2);
    int faceNo = 0;
    for (std::size_t i = 0; i + 3 < idx.size(); i += 4, ++faceNo) {
      Corner a{idx[i], static_cast<int>(i), faceNo};
      Corner b{idx[i + 1], static_cast<int>(i + 1), faceNo};
      Corner c{idx[i + 2], static_cast<int>(i + 2), faceNo};
      Corner d{idx[i + 3], static_cast<int>(i + 3), faceNo};
      if (ok(a.coord) && ok(b.coord) && ok(c.coord) && ok(d.coord)) {
        addQuad(a, b, c, d);
        continue;
      }
      if (ok(a.coord) && ok(b.coord) && ok(c.coord))
        addTriangle(a, b, c);
      if (ok(a.coord) && ok(c.coord) && ok(d.coord))
        addTriangle(a, c, d);
    }
  } else if (t == "TriangleFanSet") {
    const auto counts =
        geombounds::getField<std::vector<int>>(*geom, "fanCount", {});
    reserveRuns(counts);
    // One color/normal per fan, not per triangle.
    forEachRun(counts, [&](int v0, int c, int faceNo) {
      for (int k = 1; k + 1 < c; ++k)
        addTriangle(Corner{v0, v0, faceNo}, Corner{v0 + k, v0 + k, faceNo},
                    Corner{v0 + k + 1, v0 + k + 1, faceNo});
    });
  } else if (t == "TriangleStripSet") {
    const auto counts =
        geombounds::getField<std::vector<int>>(*geom, "stripCount", {});
    reserveRuns(counts);
    // One color/normal per strip, not per triangle.
    forEachRun(counts, [&](int v0, int c, int faceNo) {
      for (int k = 0; k + 2 < c; ++k) {
        int ai = v0 + k, bi = v0 + k + 1, di = v0 + k + 2;
        if (k & 1)
          std::swap(bi, di); // winding flip on odd triangles.
        addTriangle(Corner{ai, ai, faceNo}, Corner{bi, bi, faceNo},
                    Corner{di, di, faceNo});
      }
    });
  } else if (t == "QuadSet") {
    reserveTriangles(pts.size() / 4 * 2);
    int faceNo = 0;
    for (std::size_t i = 0; i + 3 < pts.size(); i += 4, ++faceNo) {
      int a = static_cast<int>(i), b = static_cast<int>(i + 1);
      int c = static_cast<int>(i + 2), d = static_cast<int>(i + 3);
      addQuad(Corner{a, a, faceNo}, Corner{b, b, faceNo}, Corner{c, c, faceNo},
              Corner{d, d, faceNo});
    }
  } else if (t == "IndexedLineSet" || t == "LineSet" || t == "PointSet") {
    // line/point topology. Authored normals enable lighting (§11.2.2.5).
    //
    // Each emitted index is its own expanded corner (one fresh position + a
    // 0..N-1 index entry), matching the triangle funnel's layout so the GPU
    // upload path is identical. Color is resolved per corner via the shared
    // AttrResolvers (colorPerVertex / colorIndex honored); normals use the
    // coordinate index.
    mesh.solid = false;
    const auto emitVertex = [&](const Corner &cr) {
      mesh.positions.push_back(pts[cr.coord]);
      mesh.indices.push_back(static_cast<std::uint32_t>(mesh.indices.size()));
      mesh.sourceCoordIndex.push_back(static_cast<std::uint32_t>(cr.coord));
      if (attrs.hasNormal)
        mesh.normals.push_back(cr.coord < static_cast<int>(attrs.normals.size())
                                   ? attrs.normals[cr.coord]
                                   : SFVec3f{0, 0, 0});
      if (attrs.hasNormal)
        mesh.sourceNormalIndex.push_back(static_cast<std::uint32_t>(cr.coord));
      if (attrs.hasColor) {
        int s = AttrResolvers::pickIndex(attrs.colors, attrs.colorIndex,
                                         attrs.colorPerVertex, cr);
        mesh.colors.push_back(s < 0 ? SFColorRGBA{1.0f, 1.0f, 1.0f, 1.0f}
                                    : attrs.colors[s]);
      }
    };

    if (t == "IndexedLineSet") {
      // coordIndex: each -1-delimited run is a POLYLINE; emit it as consecutive
      // vertex pairs (segment endpoints) so a GL_LINES draw renders the whole
      // polyline (v0-v1, v1-v2, ...). colorPerVertex=false => one color per
      // polyline (face); colorPerVertex=true => per coordIndex element.
      mesh.topology = Topology::Lines;
      const auto idx =
          geombounds::getField<std::vector<int>>(*geom, "coordIndex", {});
      std::vector<Corner> run;
      int faceNo = 0;
      const auto flush = [&] {
        for (std::size_t k = 0; k + 1 < run.size(); ++k)
          if (ok(run[k].coord) && ok(run[k + 1].coord)) {
            emitVertex(run[k]);
            emitVertex(run[k + 1]);
          }
        run.clear();
        ++faceNo;
      };
      for (std::size_t p = 0; p < idx.size(); ++p) {
        if (idx[p] < 0)
          flush();
        else
          run.push_back(Corner{idx[p], static_cast<int>(p), faceNo});
      }
      if (run.size() >= 2)
        flush();
    } else if (t == "LineSet") {
      // vertexCount: MFInt32 partitioning the implicit coord run into polylines
      // (no -1 separators, no coordIndex). Each count>=2 polyline -> segment
      // pairs. colorPerVertex is implicitly per-vertex for LineSet (no per-face
      // color concept in the spec); resolve by coord/pos.
      mesh.topology = Topology::Lines;
      const auto counts =
          geombounds::getField<std::vector<int>>(*geom, "vertexCount", {});
      forEachRun(counts, [&](int v0, int c, int faceNo) {
        for (int k = 0; k + 1 < c; ++k) {
          emitVertex(Corner{v0 + k, v0 + k, faceNo});
          emitVertex(Corner{v0 + k + 1, v0 + k + 1, faceNo});
        }
      });
    } else { // PointSet
      // The whole coord `point` array is one 0..N-1 run of GL_POINTS. Color is
      // per-vertex by coord index (PointSet has no colorIndex/colorPerVertex).
      mesh.topology = Topology::Points;
      for (std::size_t i = 0; i < pts.size(); ++i)
        emitVertex(Corner{static_cast<int>(i), static_cast<int>(i), 0});
    }
  }

  batch.flush(mesh);

  // vertex-averaged normals for the triangle/quad-set family. Unlike IFS
  // and ElevationGrid (which carry a creaseAngle field — default 0 = faceted —
  // and run their own creaseAngle pass above), these sets have no creaseAngle
  // and normalPerVertex defaults TRUE, so rendering.md §11.3.2/§11.4.9 require
  // each generated per-vertex normal to be the average of all triangles sharing
  // that vertex. We reuse the creaseSmoothNormals fuser keyed on the coord
  // source id with angle PI (every incident face at a shared coord fuses). Runs
  // only when no Normal node is authored and normalPerVertex is TRUE; an
  // authored Normal or normalPerVertex=FALSE (faceted) leaves the flat per-face
  // fill untouched. The ccw negation already baked into addTriangle survives
  // averaging (the summed normals keep their reversed orientation). A
  // TriangleFanSet or TriangleStripSet uses each coordinate in one fan or strip
  // only, so keying on the coordinate averages within that fan or strip
  // (§11.4.13, §11.4.15). QuadSet's generated normals stay per face for
  // either normalPerVertex (§32.4.6).
  {
    static const std::array<const char *, 7> averagedSets = {
        "IndexedTriangleSet",    "TriangleSet",    "IndexedTriangleStripSet",
        "IndexedTriangleFanSet", "TriangleFanSet", "TriangleStripSet",
        "IndexedQuadSet"};
    const bool isAveragedSet =
        std::find_if(averagedSets.begin(), averagedSets.end(),
                     [&](const char *s) { return t == s; }) !=
        averagedSets.end();
    if (isAveragedSet && !attrs.hasNormal && attrs.normalPerVertex &&
        !mesh.normals.empty())
      // An IndexedQuadSet quad weighs once at each corner, not once per
      // triangle it was split into (§32.4.5).
      creaseSmoothNormals(mesh, mesh.sourceCoordIndex, 3.14159265358979323846f,
                          t == "IndexedQuadSet" ? &triangleFace : nullptr);
  }

  const bool pending = pendingCrease && *pendingCrease > 0.0f;
  // default (implicit) texcoords. When the geometry authored no
  // TextureCoordinate node, generate the normative bounding-box-projection UVs
  // so a consumer's texture path works even with no authored coords. An
  // authored TextureCoordinate always wins (attrs.hasTexCoord true => skip,
  // byte-unchanged — the per-corner pickT path above already populated
  // mesh.texcoords). Only for triangle topology: line/point sets carry no
  // texcoords by spec.
  if (!attrs.hasTexCoord && mesh.topology == Topology::Triangles &&
      !mesh.positions.empty()) {
    // A texture bake needs the channel count to plan its mapping. The
    // pending mesh already owns all positions needed to fill both streams.
    if (pending)
      mesh.texcoordSets.emplace_back();
    // Amortize the projection table only on heavily shared coordinates.
    else if (pts.size() <= mesh.positions.size() / 4 && mesh.positions.size() <= opt.maxMeshVertices)
      generateDefaultTexCoords(mesh, pts);
    else
      generateDefaultTexCoords(mesh);
  }

  mesh.hasNormals = pending || !mesh.normals.empty();
  mesh.hasColors = !mesh.colors.empty();
  if (tangentGap || mesh.tangents.size() != mesh.positions.size())
    mesh.tangents.clear();
  mesh.hasTangents = !mesh.tangents.empty();
  return mesh;
}

} // namespace x3d::runtime::extract
