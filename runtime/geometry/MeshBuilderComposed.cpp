// Expand indexed faces, triangle sets and quad sets into per-corner mesh streams.
#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
#include <span>

namespace x3d::runtime::extract::mesh_detail {

const std::vector<std::array<int, 3>> &EarClipper::clip(const std::vector<SFVec3f> &poly) {
  tris.clear();
  const int n = static_cast<int>(poly.size());
  if (n < 3)
    return tris;

  // Work in double, relative to the first corner, so that a face far from the
  // origin keeps its normal.
  rel.resize(n);
  for (int i = 0; i < n; ++i)
    rel[i] = {double(poly[i].x) - poly[0].x, double(poly[i].y) - poly[0].y,
              double(poly[i].z) - poly[0].z};
  // Newell normal of the ring (robust for non-planar / concave polygons).
  SFVec3d nrm{0, 0, 0};
  for (int i = 0; i < n; ++i) {
    const SFVec3d &a = rel[i];
    const SFVec3d &b = rel[(i + 1) % n];
    nrm.x += (a.y - b.y) * (a.z + b.z);
    nrm.y += (a.z - b.z) * (a.x + b.x);
    nrm.z += (a.x - b.x) * (a.y + b.y);
  }
  const double nl = std::hypot(nrm.x, nrm.y, nrm.z);
  if (!(nl > 0) || !std::isfinite(nl))
    return tris; // fully degenerate ring.
  if (n == 3) {
    if (poly[0] != poly[1] && poly[1] != poly[2] && poly[2] != poly[0])
      tris.push_back({0, 1, 2});
    return tris;
  }
  nrm = SFVec3d{nrm.x / nl, nrm.y / nl, nrm.z / nl};

  // Build an in-plane orthonormal basis (u,v) so v = nrm x u; a (u,v)
  // coordinate pair preserves the polygon's CCW orientation about nrm.
  const SFVec3d ref = (std::fabs(nrm.x) < 0.9) ? SFVec3d{1, 0, 0} : SFVec3d{0, 1, 0};
  SFVec3d u{ref.y * nrm.z - ref.z * nrm.y, ref.z * nrm.x - ref.x * nrm.z,
            ref.x * nrm.y - ref.y * nrm.x};
  const double ul = std::hypot(u.x, u.y, u.z);
  u = SFVec3d{u.x / ul, u.y / ul, u.z / ul};
  const SFVec3d v{nrm.y * u.z - nrm.z * u.y, nrm.z * u.x - nrm.x * u.z,
                  nrm.x * u.y - nrm.y * u.x};

  // Project in double: a vertex on an ear's edge must not drift outside it.
  pp.resize(n);
  double minX = 0, maxX = 0, minY = 0, maxY = 0;
  for (int i = 0; i < n; ++i) {
    const SFVec3d &q = rel[i];
    pp[i] = P2{q.x * u.x + q.y * u.y + q.z * u.z, q.x * v.x + q.y * v.y + q.z * v.z};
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
  auto samePoint = [&](int i, int j) { return poly[i] == poly[j]; };

  // A repeated corner bounds nothing: keep the first of each run.
  rem.clear();
  for (int i = 0; i < n; ++i)
    if (rem.empty() || !samePoint(rem.back(), i))
      rem.push_back(i);
  while (rem.size() > 1 && samePoint(rem.front(), rem.back()))
    rem.pop_back();

  // A ring that reaches a hole through a bridge passes the bridge's ends twice,
  // so a vertex of the ring can share the position of an ear's corner. It
  // blocks the ear only if the ring runs from there into the ear: `w` is a ring
  // neighbour of the vertex at corner q, whose ear edges go to `next` and `prev`.
  auto entersCorner = [&](const P2 &q, const P2 &next, const P2 &prev, const P2 &w) {
    const double reach = tol * std::hypot(w.x - q.x, w.y - q.y);
    return crossZ(q, next, w) > reach && crossZ(q, w, prev) > reach;
  };

  // Ear clipping is O(n^2)..O(n^3) in the ring size, and the ring comes from
  // untrusted coordIndex/crossSection data. Spend at most kEarClipWork corner
  // and containment tests per polygon; past that, fan the remaining ring.
  constexpr std::size_t kEarClipWork = std::size_t{1} << 22;
  std::size_t work = 0;
  while (static_cast<int>(rem.size()) > 3) {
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
      for (int j = 0; j < m && ear; ++j) {
        const int vj = rem[j];
        if (vj == ia || vj == ib || vj == ic || !inTri(pp[vj], a, b, c))
          continue;
        const P2 &before = pp[rem[(j + m - 1) % m]], &after = pp[rem[(j + 1) % m]];
        const auto enters = [&](const P2 &q, const P2 &next, const P2 &prev) {
          return entersCorner(q, next, prev, before) || entersCorner(q, next, prev, after);
        };
        if (samePoint(vj, ia))
          ear = !enters(a, b, c);
        else if (samePoint(vj, ib))
          ear = !enters(b, c, a);
        else if (samePoint(vj, ic))
          ear = !enters(c, a, b);
        else
          ear = false;
      }
      if (!ear)
        continue;
      tris.push_back({ia, ib, ic});
      rem.erase(rem.begin() + i);
      clipped = true;
      break;
    }
    // Clipping can leave a corner without area, such as the end of a spent
    // bridge, in the way of every ear. Dropping it loses nothing.
    for (int i = 0; i < m && !clipped; ++i) {
      const P2 &a = pp[rem[(i + m - 1) % m]], &b = pp[rem[i]], &c = pp[rem[(i + 1) % m]];
      const double longest = std::max(std::hypot(b.x - a.x, b.y - a.y),
                                      std::hypot(c.x - b.x, c.y - b.y));
      if (std::abs(crossZ(a, b, c)) <= tol * longest) {
        rem.erase(rem.begin() + i);
        clipped = true;
      }
    }
    if (!clipped)
      break; // numerically stuck — bail with what we have.
  }
  if (rem.size() == 3)
    tris.push_back({rem[0], rem[1], rem[2]});
  return tris;
}

std::vector<std::array<int, 3>> earClipPolygon(const std::vector<SFVec3f> &poly) {
  return EarClipper{}.clip(poly);
}

namespace {
SFColorRGBA cornerColor(const AttrResolvers &attrs, const Corner &corner) {
  const int index = AttrResolvers::pickIndex(attrs.colors, attrs.colorIndex,
                                            attrs.colorPerVertex, corner);
  return index < 0 ? SFColorRGBA{1, 1, 1, 1} : attrs.colors[index];
}

SFVec3f flatNormal(const MeshData &mesh, SFVec3f n) {
  // ccw=FALSE reverses generated normals without changing the authored winding.
  return mesh.ccw ? n : SFVec3f{-n.x, -n.y, -n.z};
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
                      std::span<const int> idx, const AttrResolvers &attrs,
                      std::size_t limit, bool deferNormals) {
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

void CoordinateSet::build(const MeshBuildOptions &opt, float *pendingCrease) {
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

  MFInt32 localIndices;
  const auto indices = [&]() -> std::span<const int> {
    if (const auto *field = findField(*geom, "index"); field && field->get)
      if (const auto *values = fieldPtr<MFInt32>(*geom, *field))
        return *values;
    localIndices = geombounds::getField<MFInt32>(*geom, "index", {});
    return localIndices;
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
      reserveIndexedRuns(idx);
      // A face is a maximal run between -1 separators. `pos` tracks the
      // positional offset within `idx` (so normalIndex/colorIndex/texCoordIndex
      // line up with coordIndex element-for-element). face counts faces (per-face
      // attributes).
      std::vector<Corner> face, valid;
      std::vector<SFVec3f> poly;
      EarClipper clipper;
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
          valid.clear();
          poly.clear();
          for (const Corner &c : face)
            if (ok(c.coord)) {
              valid.push_back(c);
              poly.push_back(pts[c.coord]);
            }
          for (const auto &tri : clipper.clip(poly))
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
    if (std::all_of(idx.begin(), idx.end(), [&](int i) { return ok(i); }))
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
    if (std::all_of(idx.begin(), idx.end(), [&](int i) { return ok(i); }))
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
    buildLinesAndPoints();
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
}

} // namespace x3d::runtime::extract::mesh_detail
