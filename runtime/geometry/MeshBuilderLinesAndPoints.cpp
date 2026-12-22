#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "GeometryFields.hpp"
#include "x3d/nodes/GaussianSplats.hpp"

#include <algorithm>
#include <cmath>

namespace x3d::runtime::extract::mesh_detail {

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

void CoordinateSet::buildLinesAndPoints() {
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

} // namespace x3d::runtime::extract::mesh_detail
