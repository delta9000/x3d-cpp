#include "ValidateInternal.hpp"
#include "GeoNodes.hpp"
#include "FieldRead.hpp"
#include "x3d/nodes/Color.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/IndexedLineSet.hpp"
#include "x3d/nodes/MultiTextureCoordinate.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/TextureCoordinate.hpp"
#include "x3d/nodes/TextureCoordinate3D.hpp"
#include "x3d/nodes/TextureCoordinate4D.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <limits>
#include <optional>
#include <span>
#include <unordered_set>
#include <vector>

namespace x3d::runtime::validation_detail {

void Surroundings::read(const std::shared_ptr<X3DNode> &root, const X3DNode *above) {
  if (!root || !above_.emplace(root.get(), above).second) return;
  std::vector<const X3DNode *> pending{root.get()};
  while (!pending.empty()) {
    const auto *node = pending.back();
    pending.pop_back();
    forEachChild(*node, [&](const auto &child) {
      if (above_.emplace(child.get(), node).second) pending.push_back(child.get());
    });
  }
}

std::string Surroundings::of(const X3DNode &node) {
  if (!std::exchange(read_, true)) {
    if (scene_) {
      for (const auto &root : scene_->rootNodes) read(root, nullptr);
      for (const auto &placement : scene_->protoPeerPlacements) read(placement.peer.lock(), placement.primary.lock().get());
      for (const auto &[primary, instance] : scene_->expandedSources)
        for (const auto &field : instance.fieldValues)
          for (const auto &value : field.nodeValue)
            if (value) given_.emplace(value.get(), primary);
    } else {
      for (const auto &root : declaration_->body.nodes) read(root, nullptr);
    }
  }
  std::unordered_set<const X3DNode *> givenTo; // instances whose body the way up does not start in
  const auto *at = &node;
  for (auto step = above_.find(at); step != above_.end(); step = above_.find(at)) {
    // The first node of a PROTO body has the DEF of its instance.
    if (scene_)
      if (const auto instance = scene_->expandedSources.find(const_cast<X3DNode *>(at));
          instance != scene_->expandedSources.end() && !givenTo.contains(at))
        return "in PROTO '" + instance->second.name + "'";
    if (!at->getDEF().empty()) return "in DEF '" + at->getDEF() + "'";
    for (auto [given, end] = given_.equal_range(at); given != end; ++given) givenTo.insert(given->second);
    if (!(at = step->second)) break;
  }
  return declaration_ ? "in PROTO '" + declaration_->name + "'" : std::string();
}

void locate(Diagnostics &out, std::size_t first, const X3DNode &node, Surroundings *around) {
  const std::string &def = node.getDEF();
  for (std::size_t i = first; i < out.size(); ++i) {
    std::string &message = out[i].message;
    if (out[i].line == 0) out[i].line = node.sourceLine();
    const auto has = [&](const char *text) { return message.find(text) != std::string::npos; };
    if (has("(DEF '") || has("(in DEF '") || has("(in PROTO '") || has("(line ")) continue;
    const auto place = def.empty() ? (around ? around->of(node) : std::string()) : "DEF '" + def + "'";
    if (place.empty() || (!def.empty() && message.find("'" + def + "'") != std::string::npos))
      message += lineSuffix(node.sourceLine());
    else
      message += " (" + place + (node.sourceLine() ? ", line " + std::to_string(node.sourceLine()) : "") + ")";
  }
}

// --- coordIndex on indexed geometry -------------------------------------------

template <class Geometry>
void coordIndexCheck(const X3DNode &node, Category category, const char *type, Diagnostics &out) {
  const auto *geometry = dynamic_cast<const Geometry *>(&node);
  if (!geometry || !geometry->getCoordIndex().empty()) return;
  // An empty Coordinate (no points) is not an error.
  const auto *coord = dynamic_cast<const x3d::nodes::Coordinate *>(geometry->getCoord().get());
  if (!coord || coord->getPoint().empty()) return;
  add(out, category, Severity::Error,
      std::string(type) + " has Coordinate with " + std::to_string(coord->getPoint().size()) +
          " point(s) but empty coordIndex — coordIndex is required when coord is set");
}

// Checks each indexed geometry node once, however many USEs reach it, with an
// explicit stack (a doubling DAG of USEs made the per-use walk exponential).
void walkCoordIndex(const X3DNode &root, Diagnostics &out,
                    std::unordered_set<const X3DNode *> &seen, Surroundings &around) {
  std::vector<const X3DNode *> stack{&root};
  while (!stack.empty()) {
    const X3DNode *node = stack.back();
    stack.pop_back();
    if (!seen.insert(node).second) continue;
    const std::string type = node->nodeTypeName();
    const auto firstIssue = out.size();
    if (type == "IndexedFaceSet")
      coordIndexCheck<x3d::nodes::IndexedFaceSet>(*node, Category::IfsCoordIndex, "IndexedFaceSet", out);
    else if (type == "IndexedLineSet")
      coordIndexCheck<x3d::nodes::IndexedLineSet>(*node, Category::IlsCoordIndex, "IndexedLineSet", out);
    locate(out, firstIssue, *node, &around);
    forEachChild(*node, [&](const auto &child) { stack.push_back(child.get()); });
  }
}

// X3D 4.0 requires coordIndex when coord is set; in older versions an empty
// coordIndex renders nothing. The readers turn a missing attribute into an
// empty array, so older files cannot be told apart and are not checked.
void indexedGeometry(const X3DDocument &doc, Diagnostics &out) {
  if (doc.version.empty() || doc.version < "4.0") return;
  std::unordered_set<const X3DNode *> seen;
  Surroundings around(doc.scene);
  for (const auto &root : doc.scene.rootNodes)
    if (root) walkCoordIndex(*root, out, seen, around);
  // Expanded PROTO bodies keep their non-primary nodes beside the scene.
  for (const auto &peer : doc.scene.protoPeerNodes)
    if (peer) walkCoordIndex(*peer, out, seen, around);
}

// Use the authored precision to test coincidence. Geospatial
// coordinates are compared in geocentric metres, where planes and crossings
// are preserved by the translation and rotation of GeoOrigin.
std::vector<core::SFVec3d> indexedFacePoints(const nodes::IndexedFaceSet &mesh) {
  const auto *coordinates = mesh.getCoord().get();
  if (const auto *d = dynamic_cast<const nodes::CoordinateDouble *>(coordinates))
    return d->getPoint();
  std::vector<core::SFVec3d> points;
  if (const auto *f = dynamic_cast<const nodes::Coordinate *>(coordinates)) {
    points.reserve(f->getPoint().size());
    for (const auto &p : f->getPoint()) points.push_back({p.x, p.y, p.z});
  } else if (const auto *g = dynamic_cast<const nodes::GeoCoordinate *>(coordinates)) {
    const auto system = geo::systemOf(*g);
    points.reserve(g->getPoint().size());
    for (const auto &p : g->getPoint()) {
      core::SFVec3d point;
      if (!geo::toGeocentric(system, p, point, geo::builtinProjection()))
        point = {std::numeric_limits<double>::quiet_NaN(), 0, 0};
      points.push_back(point);
    }
  }
  return points;
}

using FacePoint = std::array<double, 3>;

double faceDot(const FacePoint &a, const FacePoint &b) {
  return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

FacePoint faceCross(const FacePoint &a, const FacePoint &b) {
  return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
          a[0] * b[1] - a[1] * b[0]};
}

bool faceEdgesCross(const std::vector<FacePoint> &points, const FacePoint &normal) {
  const auto dominant = std::max_element(normal.begin(), normal.end(),
      [](double a, double b) { return std::abs(a) < std::abs(b); });
  const auto axis = static_cast<std::size_t>(dominant - normal.begin());
  const auto u = (axis + 1) % 3;
  const auto v = (axis + 2) % 3;
  const auto orient = [u, v](const FacePoint &a, const FacePoint &b, const FacePoint &c) {
    const auto area = (b[u] - a[u]) * (c[v] - a[v]) - (b[v] - a[v]) * (c[u] - a[u]);
    return (area > 0) - (area < 0);
  };
  struct Edge {
    std::size_t a, b;
    double u0, u1, v0, v1;
  };
  std::vector<Edge> edges;
  edges.reserve(points.size());
  for (std::size_t i = 0; i < points.size(); ++i) {
    const auto j = (i + 1) % points.size();
    const auto [u0, u1] = std::minmax(points[i][u], points[j][u]);
    const auto [v0, v1] = std::minmax(points[i][v], points[j][v]);
    edges.push_back({i, j, u0, u1, v0, v1});
  }
  std::ranges::sort(edges, {}, &Edge::u0);
  for (std::size_t i = 0; i < edges.size(); ++i) {
    const auto &a = edges[i];
    for (std::size_t j = i + 1; j < edges.size() && edges[j].u0 <= a.u1; ++j) {
      const auto &b = edges[j];
      if (a.v1 < b.v0 || b.v1 < a.v0) continue;
      const auto o1 = orient(points[a.a], points[a.b], points[b.a]);
      const auto o2 = orient(points[a.a], points[a.b], points[b.b]);
      if (a.b == b.a || b.b == a.a) {
        // Neighbours share an endpoint, but a backtracking overlap is invalid.
        if (o1 == 0 && o2 == 0 &&
            (std::max(a.u0, b.u0) < std::min(a.u1, b.u1) ||
             std::max(a.v0, b.v0) < std::min(a.v1, b.v1)))
          return true;
        continue;
      }
      const auto o3 = orient(points[b.a], points[b.b], points[a.a]);
      const auto o4 = orient(points[b.a], points[b.b], points[a.b]);
      if (o1 * o2 <= 0 && o3 * o4 <= 0) return true;
    }
  }
  return false;
}

std::size_t indexedAttributeCount(std::span<const int> indices) {
  const int maxIndex = indices.empty() ? -1 : std::ranges::max(indices);
  return maxIndex < 0 ? 0 : static_cast<std::size_t>(maxIndex) + 1;
}

// §13.3.6. Parallel vertex indices have the same separator positions as
// coordIndex. An unused tail may contain additional nonnegative indices.
std::size_t indexedFaceAttribute(std::string_view field, std::span<const int> indices,
                                 std::span<const int> coordinates, std::size_t faces,
                                 bool perVertex, Diagnostics &out) {
  if (indices.empty()) return perVertex ? indexedAttributeCount(coordinates) : faces;
  const auto minimum = perVertex ? coordinates.size() : faces;
  bool valid = indices.size() >= minimum;
  for (std::size_t i = 0; valid && i < indices.size(); ++i) {
    const bool separator = perVertex && i < coordinates.size() && coordinates[i] == -1;
    valid = separator ? indices[i] == -1 : indices[i] >= 0;
  }
  if (!valid)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet." + std::string(field) +
        (perVertex ? " requires enough indices and the same face separators as coordIndex"
                   : " requires at least one nonnegative index per face and no negative indices"));
  return indexedAttributeCount(indices);
}

void indexedFaceAttributeValues(std::string_view field, std::size_t count,
                                std::size_t required, Diagnostics &out) {
  if (count < required)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet." + std::string(field) +
        " requires at least " + std::to_string(required) + " values for the selected indices");
}

void indexedFaceTextureValues(const X3DNode &node, std::size_t required, Diagnostics &out) {
  if (const auto *tex = dynamic_cast<const nodes::TextureCoordinate *>(&node))
    indexedFaceAttributeValues("texCoord", tex->getPoint().size(), required, out);
  else if (const auto *tex = dynamic_cast<const nodes::TextureCoordinate3D *>(&node))
    indexedFaceAttributeValues("texCoord", tex->getPoint().size(), required, out);
  else if (const auto *tex = dynamic_cast<const nodes::TextureCoordinate4D *>(&node))
    indexedFaceAttributeValues("texCoord", tex->getPoint().size(), required, out);
}

void indexedFaceAttributes(const nodes::IndexedFaceSet &mesh, std::span<const int> indices,
                           std::size_t faces, Diagnostics &out) {
  if (const auto &color = mesh.getColor()) {
    const auto required = indexedFaceAttribute("colorIndex", mesh.getColorIndex(), indices,
                                               faces, mesh.getColorPerVertex(), out);
    if (const auto *rgb = dynamic_cast<const nodes::Color *>(color.get()))
      indexedFaceAttributeValues("color", rgb->getColor().size(), required, out);
    else if (const auto *rgba = dynamic_cast<const nodes::ColorRGBA *>(color.get()))
      indexedFaceAttributeValues("color", rgba->getColor().size(), required, out);
  }
  if (const auto &normal = mesh.getNormal()) {
    const auto required = indexedFaceAttribute("normalIndex", mesh.getNormalIndex(), indices,
                                               faces, mesh.getNormalPerVertex(), out);
    if (const auto *values = dynamic_cast<const nodes::Normal *>(normal.get()))
      indexedFaceAttributeValues("normal", values->getVector().size(), required, out);
  }
  if (const auto &texture = mesh.getTexCoord()) {
    const auto required = indexedFaceAttribute("texCoordIndex", mesh.getTexCoordIndex(), indices,
                                               faces, true, out);
    if (const auto *multi = dynamic_cast<const nodes::MultiTextureCoordinate *>(texture.get())) {
      for (const auto &child : multi->getTexCoord())
        if (child) indexedFaceTextureValues(*child, required, out);
    } else {
      indexedFaceTextureValues(*texture, required, out);
    }
  }
}

void indexedFaceSetValues(const nodes::IndexedFaceSet &mesh, Diagnostics &out) {
  const auto indices = std::span<const int>(mesh.getCoordIndex());
  if (indices.empty()) return;
  const auto coordinates = indexedFacePoints(mesh);
  const bool single = dynamic_cast<const nodes::Coordinate *>(mesh.getCoord().get()) != nullptr;
  const auto outOfBounds = std::ranges::find_if(indices, [&](int index) {
    return index < -1 || (index >= 0 && static_cast<std::size_t>(index) >= coordinates.size());
  });
  // The first face with each defect, counted from 0.
  std::size_t faceNumber = 0;
  std::optional<std::size_t> coincident, nonPlanar, crossed;
  const auto inspect = [&](std::span<const int> face) {
    if (face.size() < 3) {
      if (!coincident) coincident = faceNumber;
      return;
    }
    std::vector<FacePoint> points;
    points.reserve(face.size());
    for (int index : face) {
      if (index < 0 || static_cast<std::size_t>(index) >= coordinates.size()) return;
      const auto &p = coordinates[index];
      if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) {
        if (!nonPlanar) nonPlanar = faceNumber;
        return;
      }
      points.push_back({p.x, p.y, p.z});
    }
    const auto second = std::ranges::find_if(points, [&](const auto &p) {
      return p != points.front();
    });
    if (second == points.end() ||
        std::none_of(std::next(second), points.end(), [&](const auto &p) {
          return p != points.front() && p != *second;
        })) {
      if (!coincident) coincident = faceNumber;
      return;
    }

    // Work in units of the face extent, so the planarity tolerance does not
    // depend on world translation, model size or the chosen UNIT.
    // Single-precision coordinates are themselves rounded, in proportion to
    // their size and not to the extent of the face.
    FacePoint magnitude{};
    if (single)
      for (const auto &p : points)
        for (std::size_t i = 0; i < p.size(); ++i) magnitude[i] = std::max(magnitude[i], std::abs(p[i]));
    const auto origin = points.front();
    double extent = 0;
    for (auto &p : points)
      for (std::size_t i = 0; i < p.size(); ++i) {
        p[i] -= origin[i];
        extent = std::max(extent, std::abs(p[i]));
      }
    for (auto &p : points)
      for (auto &component : p) component /= extent;

    const auto axis = *std::ranges::max_element(points, {}, [](const auto &p) { return faceDot(p, p); });
    FacePoint normal{};
    for (const auto &p : points) {
      const auto candidate = faceCross(axis, p);
      if (faceDot(candidate, candidate) > faceDot(normal, normal)) normal = candidate;
    }
    const auto length = std::sqrt(faceDot(normal, normal));
    double rounding = 0; // along the normal
    for (std::size_t i = 0; i < normal.size(); ++i) rounding += std::abs(normal[i]) * magnitude[i] / extent;
    const double tolerance = 1.0e-6 * length + 4 * std::numeric_limits<float>::epsilon() * rounding;
    if (length == 0 || std::ranges::any_of(points, [&](const auto &p) {
          return std::abs(faceDot(normal, p)) > tolerance;
        })) {
      if (!nonPlanar) nonPlanar = faceNumber;
      return;
    }
    if (!crossed && faceEdgesCross(points, normal)) crossed = faceNumber;
  };
  std::size_t first = 0;
  for (std::size_t i = 0; i < indices.size(); ++i) {
    if (indices[i] != -1) continue;
    inspect(indices.subspan(first, i - first));
    first = i + 1;
    ++faceNumber;
  }
  if (first < indices.size()) inspect(indices.subspan(first));
  if (outOfBounds != indices.end())
    add(out, Category::Value, Severity::Error, "IndexedFaceSet coordIndex refers to a missing coordinate: " +
        (*outOfBounds < 0 ? "an index below -1"
                          : "index " + std::to_string(*outOfBounds) + ", but coord has " +
                                std::to_string(coordinates.size()) + " point(s)"));
  if (coincident)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet face requires three non-coincident vertices: face " +
        std::to_string(*coincident) + " of coordIndex");
  if (nonPlanar)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet face must define a planar polygon: face " +
        std::to_string(*nonPlanar) + " of coordIndex");
  if (crossed)
    add(out, Category::Value, Severity::Error, "IndexedFaceSet face must be non-self-intersecting: face " +
        std::to_string(*crossed) + " of coordIndex");
  indexedFaceAttributes(mesh, indices,
      static_cast<std::size_t>(std::ranges::count(indices, -1)) + (indices.back() != -1), out);
}

// Table 13.2 adds two file restrictions to the general face definition.
void restrictedIndexedFaces(const nodes::IndexedFaceSet &mesh, Diagnostics &out) {
  const auto &indices = mesh.getCoordIndex();
  if (indices.empty()) return;
  if (indices.back() != -1)
    add(out, Category::Value, Severity::Error,
        "IndexedFaceSet profile requires the last face to end with -1");
  std::unordered_set<int> face;
  for (const int index : indices) {
    if (index == -1) {
      face.clear();
    } else if (!face.insert(index).second) {
      add(out, Category::Value, Severity::Error,
          "IndexedFaceSet profile face permits no repeated coordIndex");
      break;
    }
  }
}

} // namespace x3d::runtime::validation_detail
