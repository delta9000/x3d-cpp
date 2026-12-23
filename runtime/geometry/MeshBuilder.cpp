// Dispatch local mesh construction and apply the shared size and attribute checks.
#include "geometry/mesh_builder/MeshBuilderDetail.hpp"
#include "CoordDisplacers.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "TextExtract.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/ElevationGrid.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/X3DVolumeDataNode.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace x3d::runtime::extract {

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
// The source vertex of each emitted corner: the height-grid vertex for
// ElevationGrid, the Coordinate point for the composed, line and point sets.
const std::vector<std::uint32_t> &sourceVertices(const X3DNode &geom, const MeshData &mesh) {
  return dynamic_cast<const x3d::nodes::ElevationGrid *>(&geom) != nullptr ? mesh.latticeIndex
                                                                           : mesh.sourceCoordIndex;
}

// §24.4.3: one FogCoordinate depth per source vertex, repeated onto each
// emitted corner. A short list repeats its last value; depths are clamped to
// the field's [0,1] range.
void applyFogCoordinate(const X3DNode &geom, MeshData &mesh) {
  const auto fog = geombounds::getNode(geom, "fogCoord");
  if (!fog || fog->nodeTypeName() != "FogCoordinate")
    return;
  const auto depth = geombounds::getField<MFFloat>(*fog, "depth", {});
  const auto &source = sourceVertices(geom, mesh);
  if (depth.empty() || mesh.positions.empty() || source.size() != mesh.positions.size())
    return;
  mesh.fogDepths.resize(mesh.positions.size());
  for (std::size_t i = 0; i < source.size(); ++i)
    mesh.fogDepths[i] =
        std::clamp(depth[std::min<std::size_t>(source[i], depth.size() - 1)], 0.0f, 1.0f);
}

// §31.2.2.4: attrib values map one to one to the source vertices, repeated onto
// each emitted corner. A vertex past the end of the values gets zeros.
void applyVertexAttributes(const X3DNode &geom, MeshData &mesh) {
  const auto &source = sourceVertices(geom, mesh);
  if (mesh.positions.empty() || source.size() != mesh.positions.size())
    return;
  for (const auto &node : geombounds::getField<MFNode>(geom, "attrib", {})) {
    if (!node) continue;
    if (mesh.vertexAttributes.size() == mesh_detail::kMaxVertexAttributes) break;
    const std::string type = node->nodeTypeName();
    MeshData::VertexAttribute attr;
    attr.name = geombounds::getField<SFString>(*node, "name", {});
    std::vector<float> values;
    if (type == "FloatVertexAttribute") {
      const int components = geombounds::getField<SFInt32>(*node, "numComponents", 4);
      if (components < 1 || components > 4) continue;
      attr.components = static_cast<std::uint32_t>(components);
      values = geombounds::getField<std::vector<float>>(*node, "value", {});
    } else if (type == "Matrix3VertexAttribute") {
      attr.components = 9;
      for (const auto &m : geombounds::getField<MFMatrix3f>(*node, "value", {}))
        for (const auto &row : m.matrix) values.insert(values.end(), row, row + 3);
    } else if (type == "Matrix4VertexAttribute") {
      attr.components = 16;
      for (const auto &m : geombounds::getField<MFMatrix4f>(*node, "value", {}))
        for (const auto &row : m.matrix) values.insert(values.end(), row, row + 4);
    } else continue;
    attr.values.reserve(source.size() * attr.components);
    for (const std::size_t vertex : source) {
      const std::size_t offset = vertex * attr.components;
      if (offset + attr.components <= values.size())
        attr.values.insert(attr.values.end(), values.begin() + offset,
                           values.begin() + offset + attr.components);
      else
        attr.values.insert(attr.values.end(), attr.components, 0.0f);
    }
    mesh.vertexAttributes.push_back(std::move(attr));
  }
}
} // namespace

static MeshData buildLocalMeshUnfogged(const X3DNode *geom,
                                       const geo::GeoProjection &projection,
                                       const MeshBuildOptions &opt, bool *recognized,
                                       float *pendingCrease);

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
    applyVertexAttributes(*geom, mesh);
    if (mesh.hasColors && !mesh.splats)
      if (auto color = geombounds::getNode(*geom, "color"))
        mesh.colorsHaveAlpha = color->nodeTypeName() == "ColorRGBA";
  }
  return mesh;
}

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
    const auto size = geombounds::getField<SFVec3f>(*geom, "dimensions", SFVec3f{1, 1, 1});
    tessellateBox(mesh, {std::fabs(size.x), std::fabs(size.y), std::fabs(size.z)});
    mesh.hasNormals = !mesh.normals.empty();
    return mesh;
  }
  Builder builder{geom, projection, opt, t, mesh};
  if (builder.buildNurbs())
    return mesh;

  // Text carries no coord node — its glyph-quad mesh is synthesized
  // from the §15 layout engine + the embedder's FontMetrics seam (held on opt).
  // The Text node's outputOnly fields (textBounds/lineBounds/origin) are set by
  // the SceneExtractor (it owns the non-const node); buildLocalMesh produces
  // only the geometry here. Returns isGlyphMesh=true, two-sided.
  if (t == "Text") {
    return buildTextMesh(*geom, opt.fontMetrics, nullptr, nullptr, opt.fontShaper);
  }

  if (builder.buildElevationGrid() || builder.buildPrimitive() || builder.buildExtrusion())
    return mesh;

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
      displaceCoordOwnerPoints(*opt.hanimCoordOwner, *coord, localPoints);
  }
  const auto &pts = stored ? *stored : localPoints;
  if (pts.empty())
    return mesh;

  AttrResolvers attrs = buildAttrs(*geom);
  CoordinateSet{geom, t, mesh, pts, attrs}.build(opt, pendingCrease);
  return mesh;
}

} // namespace x3d::runtime::extract
