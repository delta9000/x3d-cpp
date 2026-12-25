#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "ConstrainedTriangulation.hpp"
#include "GeometryFields.hpp"
#include "NurbsEval.hpp"
#include "x3d/nodes/ContourPolyline2D.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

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

// `overLimit` is set when the curve alone has more edges than the triangulation
// accepts.
std::vector<SFVec2d> trimSegment(const X3DNode &node, int density,
                                 nurbs::NurbsWeightMode weightMode, bool &overLimit) {
  using namespace geombounds;
  if (node.nodeTypeName() == "ContourPolyline2D")
    return getField<MFVec2d>(node, "controlPoint", {});
  if (node.nodeTypeName() != "NurbsCurve2D")
    return {};
  auto points = getField<MFVec2d>(node, "controlPoint", {});

  nurbs::BasicCurveDef<SFVec3d> c;
  c.order = getField<SFInt32>(node, "order", 3);
  if (!nurbs::detail::validOrder(c.order, points.size()))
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
    if (points.size() > triangulation::kMaxTriangulationEdges) {
      overLimit = true;
      return {};
    }
  }
  append(c.knot[n]);
  return points;
}

// How far apart two trim parameters of the unit domain may be and still count
// as the same one.
constexpr double kTrimTolerance = 1e-12;

triangulation::Loop trimLoop(const X3DNode &contour, const nurbs::SurfaceDef &s,
                             int density, bool &overLimit) {
  const double u0 = s.uKnot[s.uOrder - 1], v0 = s.vKnot[s.vOrder - 1];
  auto joins = [](triangulation::Point a, triangulation::Point b) {
    return std::abs(a.x - b.x) <= kTrimTolerance &&
           std::abs(a.y - b.y) <= kTrimTolerance;
  };
  triangulation::Loop loop;
  for (const auto &segment :
       geombounds::getField<MFNode>(contour, "children", {})) {
    if (!segment)
      return {};
    const auto points = trimSegment(*segment, density, s.weightMode, overLimit);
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

// Give coordinates that rounding alone tells apart one value, that of the grid
// line where there is one. The sliver between them would have no area in mesh
// storage, and dropping it would leave the triangles beside it unconnected.
void alignTrimCoordinates(std::vector<triangulation::Loop> &loops,
                          double triangulation::Point::*axis, int gridSteps) {
  std::vector<std::pair<double, double *>> values; // null: a grid line
  for (int i = 0; i <= gridSteps; ++i)
    values.emplace_back(double(i) / gridSteps, nullptr);
  for (auto &loop : loops)
    for (auto &point : loop) values.emplace_back(point.*axis, &(point.*axis));
  std::ranges::sort(values, {}, &std::pair<double, double *>::first);
  for (std::size_t begin = 0, end; begin < values.size(); begin = end) {
    double shared = values[begin].first;
    for (end = begin; end < values.size() &&
                      values[end].first - values[begin].first <= kTrimTolerance;
         ++end)
      if (!values[end].second) shared = values[end].first;
    for (auto i = begin; i < end; ++i)
      if (values[i].second) *values[i].second = shared;
  }
}

double trimArea(const triangulation::Loop &loop) {
  double area = 0;
  const auto origin = loop.front();
  for (std::size_t i = 2; i < loop.size(); ++i) {
    const auto a = loop[i - 1], b = loop[i];
    area += (static_cast<double>(a.x) - origin.x) *
                (static_cast<double>(b.y) - origin.y) -
            (static_cast<double>(a.y) - origin.y) *
                (static_cast<double>(b.x) - origin.x);
  }
  return area;
}

bool isNurbsSetMember(const X3DNode &geom) {
  const std::string t = geom.nodeTypeName();
  return t == "NurbsPatchSurface" || t == "NurbsTrimmedSurface";
}

// The surface at (u,v), with the normal its neighbourhood approaches where the
// point itself has none: a pole, where a row of the control net collapses, or
// a corner whose two edges run in line.
nurbs::SurfaceSample sampleWithNormal(const nurbs::SurfaceDef &s,
                                      nurbs::detail::SurfaceSampler &sampler,
                                      double u, double v) {
  auto sample = sampler(u, v);
  const auto absent = [&] { return sample.n == SFVec3f{}; };
  if (!absent()) return sample;
  constexpr double kStep = 1e-3;
  const double du = u < 0.5 ? kStep : -kStep, dv = v < 0.5 ? kStep : -kStep;
  for (const auto &[a, b] : {std::pair{0.0, dv}, {du, 0.0}, {du, dv}}) {
    sample.n = nurbs::detail::sampleSurface(s, u + a, v + b).n;
    if (!absent()) break;
  }
  return sample;
}

// A point where the surface folds or shrinks to a curve has no normal of its
// own, nor one its neighbourhood agrees on: take that of a triangle using it.
void fillMissingNormals(MeshData &mesh) {
  for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
    const auto a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
    for (auto corner : {a, b, c})
      if (mesh.normals[corner] == SFVec3f{}) {
        const auto n = mesh_detail::faceNormal(mesh.positions[a], mesh.positions[b],
                                               mesh.positions[c]);
        mesh.normals[corner] = mesh.ccw ? n : SFVec3f{-n.x, -n.y, -n.z};
      }
  }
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
  int uSeg = setSegments > 0 ? setSegments
                                   : nurbs::tessellationToSegments(
                                         getField<SFInt32>(geom, "uTessellation", 0), uDim);
  int vSeg = setSegments > 0 ? setSegments
                                   : nurbs::tessellationToSegments(
                                         getField<SFInt32>(geom, "vTessellation", 0), vDim);
  std::vector<std::optional<nurbs::SurfaceDef>> textures;
  if (const auto tc = getNode(geom, "texCoord")) {
    if (tc->nodeTypeName() == "MultiTextureCoordinate") {
      for (const auto &child : getField<MFNode>(*tc, "texCoord", {})) {
        if (textures.size() == mesh_detail::kMaxTextureCoordinateSets) break;
        textures.push_back(child ? textureSurface(*child, s, uDim, vDim)
                                 : std::nullopt);
      }
    } else {
      textures.push_back(textureSurface(*tc, s, uDim, vDim));
    }
  }
  double perSample = double(s.uOrder) * s.vOrder;
  for (const auto &texture : textures)
    if (texture) perSample += double(texture->uOrder) * texture->vOrder;
  nurbs::fitSurfaceWork(uSeg, vSeg, perSample);
  std::vector<triangulation::Loop> loops;
  // More trim edges than the triangulation accepts draw nothing.
  std::size_t trimEdges = 0;
  bool hasOuter = false;
  for (const auto &contour : getField<MFNode>(geom, "trimmingContour", {})) {
    if (!contour || contour->nodeTypeName() != "Contour2D")
      continue;
    bool overLimit = false;
    auto loop = trimLoop(*contour, s, std::max(uSeg, vSeg), overLimit);
    if (overLimit)
      return;
    if (loop.empty())
      continue;
    trimEdges += loop.size();
    if (trimEdges > triangulation::kMaxTriangulationEdges)
      return;
    loops.push_back(std::move(loop));
  }

  alignTrimCoordinates(loops, &triangulation::Point::x, uSeg);
  alignTrimCoordinates(loops, &triangulation::Point::y, vSeg);
  std::erase_if(loops, [&](auto &loop) {
    loop.erase(std::unique(loop.begin(), loop.end()), loop.end());
    if (loop.front() == loop.back())
      loop.pop_back();
    const auto area = loop.empty() ? 0 : trimArea(loop);
    hasOuter |= area > 0;
    return area == 0;
  });

  triangulation::Triangulation domainMesh;
  if (loops.empty()) {
    const auto stride = static_cast<std::uint32_t>(uSeg + 1);
    domainMesh.vertices.reserve(std::size_t(stride) * (vSeg + 1));
    domainMesh.indices.reserve(std::size_t(uSeg) * vSeg * 6);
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

  // The grid runs along rows of constant v, the trimmed mesh along strips
  // between cuts of constant u.
  using Sampler = nurbs::detail::SurfaceSampler;
  const auto sampler = [&](const nurbs::SurfaceDef &surface) {
    return loops.empty() ? Sampler(surface, Sampler::Fixed::V, uSeg)
                         : Sampler(surface, Sampler::Fixed::U, vSeg);
  };
  auto patchSampler = sampler(s);
  std::vector<nurbs::SurfaceSample> samples;
  samples.reserve(domainMesh.vertices.size());
  for (auto &uv : domainMesh.vertices) {
    uv.x = std::clamp(uv.x, 0.0, 1.0);
    uv.y = std::clamp(uv.y, 0.0, 1.0);
    samples.push_back(sampleWithNormal(s, patchSampler, uv.x, uv.y));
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
  mesh.positions.reserve(sources.size());
  mesh.normals.reserve(sources.size());
  mesh.texcoords.reserve(sources.size());
  for (auto index : sources) {
    mesh.positions.push_back(samples[index].p);
    mesh.normals.push_back(samples[index].n);
    mesh.texcoords.push_back(samples[index].uv);
  }
  fillMissingNormals(mesh);
  for (const auto &texture : textures) {
    auto &set = mesh.texcoordSets.emplace_back();
    if (!texture) {
      set = mesh.texcoords;
      continue;
    }
    auto textureSampler = sampler(*texture);
    std::vector<SFVec2f> uvSamples;
    uvSamples.reserve(samples.size());
    for (auto [u, v] : domainMesh.vertices) {
      const auto p = textureSampler(u, v).p;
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

// Emit the surface S = (px*tx, py, px*ty) of a profile (rows) swung along a
// trajectory (columns), with normals from the two curves' tangents and
// unit-square texcoords. The cell winding follows (du x dv). ccw controls the
// front face and normal.
void emitSwungSurface(MeshData &m, const std::vector<SFVec2f> &profile,
                      const std::vector<SFVec2f> &profileTangents,
                      const std::vector<SFVec2f> &traj,
                      const std::vector<SFVec2f> &trajTangents) {
  const int rows = static_cast<int>(profile.size()), cols = static_cast<int>(traj.size());
  if (rows < 2 || cols < 2 || profileTangents.size() != profile.size() ||
      trajTangents.size() != traj.size())
    return;
  const auto grid = nurbs::swungSurfaceGrid(profile, traj);
  auto at = [&](int r, int c) -> const SFVec3f & {
    return grid[(std::size_t)r * cols + c];
  };
  // dS/du = px * (Tx, 0, Ty), so the side px lies on turns the normal. At a
  // pole px vanishes and the side is that of the nearest row beside it.
  float reach = 0;
  for (const auto &p : profile) reach = std::max(reach, std::fabs(p.x));
  std::vector<float> side(rows, 0.0f);
  for (int r = 0; r < rows; ++r)
    if (std::fabs(profile[r].x) > 1e-6f * reach)
      side[r] = profile[r].x > 0 ? 1.0f : -1.0f;
  for (int r = 1; r < rows; ++r)
    if (side[r] == 0) side[r] = side[r - 1];
  for (int r = rows - 1; r-- > 0;)
    if (side[r] == 0) side[r] = side[r + 1];
  std::vector<SFVec3f> normals(grid.size());
  for (int r = 0; r < rows; ++r)
    for (int c = 0; c < cols; ++c) {
      const SFVec2f &t = traj[c], &T = trajTangents[c], &P = profileTangents[r];
      const SFVec3d n{-double(T.y) * P.y,
                      double(P.x) * (double(T.y) * t.x - double(T.x) * t.y),
                      double(T.x) * P.y};
      const double l = std::hypot(n.x, n.y, n.z);
      if (l > 0) {
        const double scale = (m.ccw ? side[r] : -side[r]) / l;
        normals[(std::size_t)r * cols + c] = {float(n.x * scale), float(n.y * scale),
                                              float(n.z * scale)};
      }
    }
  const auto corners = std::size_t(rows - 1) * (cols - 1) * 6;
  m.positions.reserve(corners);
  m.normals.reserve(corners);
  m.texcoords.reserve(corners);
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
  fillMissingNormals(m);
  m.topology = Topology::Triangles;
  m.hasNormals = true;
}

} // namespace

std::optional<std::pair<SFVec2d, SFVec2d>> contourSegmentEnds(const X3DNode &segment) {
  bool overLimit = false;
  const auto points =
      trimSegment(segment, 1, nurbs::NurbsWeightMode::Premultiplied, overLimit);
  if (overLimit || points.size() < 2) return std::nullopt;
  return std::pair{points.front(), points.back()};
}

bool contourPointsJoin(const SFVec2d &a, const SFVec2d &b) {
  const auto near = [](double x, double y) {
    return std::abs(x - y) <= 1e-12 * std::max({1.0, std::abs(x), std::abs(y)});
  };
  return near(a.x, b.x) && near(a.y, b.y);
}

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

bool mesh_detail::Builder::buildNurbs() {
  if (t == "NurbsCurve") {
    auto cpNode = geombounds::getNode(*geom, "controlPoint");
    if (!cpNode)
      return true; // recognized, empty
    nurbs::CurveDef c;
    c.cp = geombounds::getPointsLenient(*cpNode, "point", projection);
    c.w = geombounds::getField<std::vector<double>>(*geom, "weight", {});
    c.knot = geombounds::getField<std::vector<double>>(*geom, "knot", {});
    c.order = geombounds::getField<SFInt32>(*geom, "order", 3);
    c.closed = geombounds::getField<SFBool>(*geom, "closed", false);
    c.weightMode = opt.nurbsWeightMode;

    if ((int)c.cp.size() < c.order)
      return true; // recognized, empty
    int segs = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*geom, "tessellation", 0),
        (int)c.cp.size());
    auto pts = nurbs::tessellateCurve(c, segs);
    if (pts.size() < 2)
      return true;
    for (std::size_t k = 0; k + 1 < pts.size(); ++k) {
      mesh.positions.push_back(pts[k]);
      mesh.positions.push_back(pts[k + 1]);
    }
    mesh.indices.resize(mesh.positions.size());
    for (std::uint32_t i = 0; i < mesh.indices.size(); ++i)
      mesh.indices[i] = i;
    mesh.topology = Topology::Lines;
    mesh.solid = false;
    return true;
  }

  if (t == "NurbsPatchSurface" || t == "NurbsTrimmedSurface") {
    buildNurbsPatch(mesh, *geom, projection, opt.nurbsWeightMode,
                    opt.nurbsSet ? nurbsSetSegments(*opt.nurbsSet) : 0);
    return true;
  }

  if (t == "NurbsSweptSurface") {
    auto crossNode = geombounds::getNode(*geom, "crossSectionCurve");
    auto trajNode = geombounds::getNode(*geom, "trajectoryCurve");
    if (!crossNode || !trajNode)
      return true; // recognized, empty
    nurbs::Curve2DDef cs = readControlCurve2D(*crossNode);
    cs.weightMode = opt.nurbsWeightMode;
    nurbs::CurveDef tj = readTrajectoryCurve3D(*trajNode, projection);
    tj.weightMode = opt.nurbsWeightMode;
    if ((int)cs.cp.size() < cs.order || (int)tj.cp.size() < tj.order)
      return true; // recognized, empty
    int cSeg = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*crossNode, "tessellation", 0),
        (int)cs.cp.size());
    int tSeg = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*trajNode, "tessellation", 0),
        (int)tj.cp.size());
    auto cross = nurbs::tessellateCurve2D(cs, cSeg);
    auto traj = nurbs::tessellateCurve(tj, tSeg);
    if (cross.size() < 2 || traj.size() < 2)
      return true;
    // §27.4.10: the NURBS equivalent of Extrusion. The tessellated cross
    // section is placed in the Extrusion SCP of each trajectory point (§13.3.5),
    // so the frame is continuous along any trajectory. ccw reverses the
    // normals as it does for Extrusion; the surface is smooth.
    tessellateExtrusion(mesh, cross, traj, {}, {}, /*beginCap=*/false,
                        /*endCap=*/false, /*convex=*/true, mesh.ccw,
                        /*creaseAngle=*/3.14159265358979323846f,
                        /*genTexCoords=*/true);
    mesh.hasNormals = !mesh.normals.empty();
    return true;
  }

  if (t == "NurbsSwungSurface") {
    auto profNode = geombounds::getNode(*geom, "profileCurve");
    auto trajNode = geombounds::getNode(*geom, "trajectoryCurve");
    if (!profNode || !trajNode)
      return true; // recognized, empty
    nurbs::Curve2DDef pf = readControlCurve2D(*profNode);
    pf.weightMode = opt.nurbsWeightMode;
    nurbs::Curve2DDef tj = readControlCurve2D(*trajNode);
    tj.weightMode = opt.nurbsWeightMode;
    if ((int)pf.cp.size() < pf.order || (int)tj.cp.size() < tj.order)
      return true; // recognized, empty
    int pSeg = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*profNode, "tessellation", 0),
        (int)pf.cp.size());
    int tSeg = nurbs::tessellationToSegments(
        geombounds::getField<SFInt32>(*trajNode, "tessellation", 0),
        (int)tj.cp.size());
    auto prof = nurbs::tessellateCurve2D(pf, pSeg);
    auto traj = nurbs::tessellateCurve2D(tj, tSeg);
    if (prof.size() < 2 || traj.size() < 2)
      return true;
    emitSwungSurface(mesh, prof, nurbs::curveTangents2D(pf, pSeg), traj,
                     nurbs::curveTangents2D(tj, tSeg));
    return true;
  }
  return false;
}

} // namespace x3d::runtime::extract
