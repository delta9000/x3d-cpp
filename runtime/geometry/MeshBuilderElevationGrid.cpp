#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "GeoNodes.hpp"
#include "GeometryFields.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace x3d::runtime::extract::mesh_detail {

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

bool Builder::buildElevationGrid() {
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
        mesh = {};
        mesh.droppedForSize = true;
        return true;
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
    return true;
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
    return true;
  }
  return false;
}

} // namespace x3d::runtime::extract::mesh_detail
