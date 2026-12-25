// State and helpers shared by the local mesh emitters.
#ifndef X3D_RUNTIME_DETAIL_MESH_BUILDER_DETAIL_HPP
#define X3D_RUNTIME_DETAIL_MESH_BUILDER_DETAIL_HPP

#include "MeshBuilder.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <vector>

namespace x3d::nodes { class GaussianSplats; }

namespace x3d::runtime::extract::mesh_detail {

// Every set and attribute is copied once per corner, and a file can USE one node
// in thousands of slots. Both limits are past what a GPU pipeline binds; the
// rest are ignored.
inline constexpr std::size_t kMaxTextureCoordinateSets = 32;
inline constexpr std::size_t kMaxVertexAttributes = 32;

SFVec3d triangleAreaVector(const SFVec3f &a, const SFVec3f &b, const SFVec3f &c);
SFVec3f unitNormal(const SFVec3d &n);
void generateDefaultTexCoords(MeshData &m, std::span<const SFVec3f> points);
void reserveLatticeCorners(MeshData &m, std::size_t count);
void dropEqualTexcoordWeights(MeshData &m);
void buildGaussianSplats(const x3d::nodes::GaussianSplats &g, MeshData &mesh);
// Makes the positions of `m` one polyline whose segments share their ends.
void indexPolyline(MeshData &m);
bool buildGeometry2D(MeshData &m, const X3DNode &geom, const std::string &t);

// Cuts polygons into triangles, reusing its buffers from one to the next.
class EarClipper {
public:
  // As earClipPolygon. The result holds until the next call.
  const std::vector<std::array<int, 3>> &clip(const std::vector<SFVec3f> &poly);

private:
  struct P2 {
    double x, y;
  };
  std::vector<SFVec3d> rel; // corners relative to the first
  std::vector<P2> pp;       // corners in the polygon's plane
  std::vector<int> rem;     // corners not yet clipped
  std::vector<std::array<int, 3>> tris;
};

// A family returns true for a handled type, including a degenerate empty mesh.
struct Builder {
  const X3DNode *geom;
  const geo::GeoProjection &projection;
  const MeshBuildOptions &opt;
  const std::string &t;
  MeshData &mesh;

  bool buildNurbs();
  bool buildElevationGrid();
  bool buildPrimitive();
  bool buildExtrusion();
};

struct CoordinateSet {
  const X3DNode *geom;
  const std::string &t;
  MeshData &mesh;
  const MFVec3f &pts;
  AttrResolvers &attrs;

  void build(const MeshBuildOptions &opt, float *pendingCrease);
  void buildLinesAndPoints();

  bool ok(int i) const {
    return i >= 0 && i < static_cast<int>(pts.size());
  }

  // fanCount / stripCount / vertexCount partition the implicit coord run.
  // Counts are untrusted: clamp each to the points left and stop at the end of
  // the run, so the running offset cannot overflow and a huge count cannot
  // spin. A negative count contributes no vertices.
  template <class Fn>
  void forEachRun(const std::vector<int> &counts, Fn &&fn) const {
    const auto n = static_cast<long long>(pts.size());
    long long v0 = 0;
    int faceNo = 0;
    for (int c : counts) {
      if (v0 >= n) break;
      const long long run = std::min<long long>(std::max(c, 0), n - v0);
      fn(static_cast<int>(v0), static_cast<int>(run), faceNo++);
      v0 += run;
    }
  }
};

} // namespace x3d::runtime::extract::mesh_detail
#endif
