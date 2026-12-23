#include "GeometryContent.hpp"

#include "FieldValueVisit.hpp"
#include "x3d/nodes/Arc2D.hpp"
#include "x3d/nodes/ArcClose2D.hpp"
#include "x3d/nodes/Circle2D.hpp"
#include "x3d/nodes/Color.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/Contour2D.hpp"
#include "x3d/nodes/ContourPolyline2D.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/nodes/Disk2D.hpp"
#include "x3d/nodes/ElevationGrid.hpp"
#include "x3d/nodes/Extrusion.hpp"
#include "x3d/nodes/FloatVertexAttribute.hpp"
#include "x3d/nodes/FogCoordinate.hpp"
#include "x3d/nodes/FontStyle.hpp"
#include "x3d/nodes/GaussianSplats.hpp"
#include "x3d/nodes/GeoCoordinate.hpp"
#include "x3d/nodes/GeoElevationGrid.hpp"
#include "x3d/nodes/GeoOrigin.hpp"
#include "x3d/nodes/IndexedFaceSet.hpp"
#include "x3d/nodes/IndexedLineSet.hpp"
#include "x3d/nodes/IndexedQuadSet.hpp"
#include "x3d/nodes/IndexedTriangleFanSet.hpp"
#include "x3d/nodes/IndexedTriangleSet.hpp"
#include "x3d/nodes/IndexedTriangleStripSet.hpp"
#include "x3d/nodes/LineSet.hpp"
#include "x3d/nodes/Matrix3VertexAttribute.hpp"
#include "x3d/nodes/Matrix4VertexAttribute.hpp"
#include "x3d/nodes/MultiTextureCoordinate.hpp"
#include "x3d/nodes/Normal.hpp"
#include "x3d/nodes/NurbsCurve.hpp"
#include "x3d/nodes/NurbsCurve2D.hpp"
#include "x3d/nodes/NurbsPatchSurface.hpp"
#include "x3d/nodes/NurbsSweptSurface.hpp"
#include "x3d/nodes/NurbsSwungSurface.hpp"
#include "x3d/nodes/NurbsTextureCoordinate.hpp"
#include "x3d/nodes/NurbsTrimmedSurface.hpp"
#include "x3d/nodes/PointSet.hpp"
#include "x3d/nodes/Polyline2D.hpp"
#include "x3d/nodes/Polypoint2D.hpp"
#include "x3d/nodes/QuadSet.hpp"
#include "x3d/nodes/Rectangle2D.hpp"
#include "x3d/nodes/ScreenFontStyle.hpp"
#include "x3d/nodes/Text.hpp"
#include "x3d/nodes/TextureCoordinate.hpp"
#include "x3d/nodes/TextureCoordinate3D.hpp"
#include "x3d/nodes/TextureCoordinate4D.hpp"
#include "x3d/nodes/TextureCoordinateGenerator.hpp"
#include "x3d/nodes/TriangleFanSet.hpp"
#include "x3d/nodes/TriangleSet.hpp"
#include "x3d/nodes/TriangleSet2D.hpp"
#include "x3d/nodes/TriangleStripSet.hpp"

#include <cstring>
#include <functional>
#include <string_view>
#include <typeinfo>

namespace x3d::runtime::extract::geometry_content {
namespace {

using x3d::core::X3DFieldType;
using Node = x3d::nodes::X3DNode;
using NodePtr = std::shared_ptr<Node>;

// The deepest listed content: NurbsSweptSurface, its trajectory NurbsCurve, that
// curve's GeoCoordinate and its GeoOrigin.
constexpr int kMaxDepth = 4;

template <class... T> bool exactly(const Node &n) { return ((typeid(n) == typeid(T)) || ...); }

bool eligibleGeometry(const Node &n) {
  using namespace x3d::nodes;
  return exactly<IndexedFaceSet, IndexedTriangleSet, IndexedTriangleFanSet,
                 IndexedTriangleStripSet, IndexedQuadSet, TriangleSet, TriangleFanSet,
                 TriangleStripSet, QuadSet, ElevationGrid, Extrusion, IndexedLineSet, LineSet,
                 PointSet, GeoElevationGrid, GaussianSplats, Text, NurbsCurve, NurbsPatchSurface,
                 NurbsTrimmedSurface, NurbsSweptSurface, NurbsSwungSurface, Arc2D, ArcClose2D,
                 Circle2D, Disk2D, Polyline2D, Polypoint2D, Rectangle2D, TriangleSet2D>(n);
}

bool eligibleAttribute(const Node &n) {
  using namespace x3d::nodes;
  return exactly<Coordinate, CoordinateDouble, Normal, Color, ColorRGBA, TextureCoordinate,
                 TextureCoordinate3D, TextureCoordinate4D, MultiTextureCoordinate,
                 TextureCoordinateGenerator, FogCoordinate, FloatVertexAttribute,
                 Matrix3VertexAttribute, Matrix4VertexAttribute, GeoCoordinate, GeoOrigin,
                 FontStyle, ScreenFontStyle, NurbsTextureCoordinate, NurbsCurve, NurbsCurve2D,
                 Contour2D, ContourPolyline2D>(n);
}

// What names or annotates a node, on every X3D type. FontStyle.style is an
// enum, not the SFString attribute of the same name.
bool isAnnotation(const x3d::core::FieldInfo &f) {
  const std::string_view name = f.x3dName;
  if (f.type == X3DFieldType::SFNode) return name == "metadata" || name == "IS";
  return f.type == X3DFieldType::SFString &&
         (name == "DEF" || name == "USE" || name == "class" || name == "id" || name == "style");
}

// Outputs, event sinks and annotations hold no mesh input.
bool isInput(const x3d::core::FieldInfo &f) {
  return f.get && !isAnnotation(f) && f.access != x3d::core::AccessType::OutputOnly &&
         f.access != x3d::core::AccessType::InputOnly;
}

std::string_view bytesOf(const void *data, std::size_t size) {
  return {static_cast<const char *>(data), size};
}

// Value bytes, so equality keeps signed zeros and NaN payloads distinct.
class Hasher {
public:
  explicit Hasher(ValueHashes &values) : values_(values) {}

  std::size_t result() const { return seed_; }

  void mix(std::string_view bytes) {
    std::size_t h;
    if (bytes.size() < kRemembered) {
      h = std::hash<std::string_view>{}(bytes);
    } else {
      auto [it, added] = values_.try_emplace({bytes.data(), bytes.size()}, 0);
      if (added) it->second = std::hash<std::string_view>{}(bytes);
      h = it->second;
    }
    seed_ ^= h + 0x9e3779b97f4a7c15ull + (seed_ << 6) + (seed_ >> 2);
  }

  template <class T> void add(const T &v) {
    static_assert(std::is_trivially_copyable_v<T>);
    mix(bytesOf(&v, sizeof v));
  }
  void add(const std::string &v) { mix(v); }
  void add(const x3d::core::SFImage &v) {
    add(v.width);
    add(v.height);
    add(v.numComponents);
    mix(bytesOf(v.data.data(), v.data.size()));
  }
  void add(const std::vector<bool> &v) { add(std::hash<std::vector<bool>>{}(v)); }
  template <class T> void add(const std::vector<T> &v) {
    if constexpr (std::is_trivially_copyable_v<T>) {
      mix(bytesOf(v.data(), v.size() * sizeof(T)));
    } else {
      add(v.size());
      for (const auto &e : v) add(e);
    }
  }

private:
  static constexpr std::size_t kRemembered = 256; // bytes
  ValueHashes &values_;
  std::size_t seed_ = 0;
};

template <class T> bool sameValue(const T &a, const T &b) {
  static_assert(std::is_trivially_copyable_v<T>);
  return std::memcmp(&a, &b, sizeof a) == 0;
}
bool sameValue(const std::string &a, const std::string &b) { return a == b; }
bool sameValue(const x3d::core::SFImage &a, const x3d::core::SFImage &b) { return a == b; }
bool sameValue(const std::vector<bool> &a, const std::vector<bool> &b) { return a == b; }
template <class T> bool sameValue(const std::vector<T> &a, const std::vector<T> &b) {
  if (a.size() != b.size()) return false;
  if constexpr (std::is_trivially_copyable_v<T>) {
    return a.data() == b.data() || a.empty() ||
           std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0;
  } else {
    for (std::size_t i = 0; i < a.size(); ++i)
      if (!sameValue(a[i], b[i])) return false;
    return true;
  }
}

bool hashNode(Hasher &hasher, const Node &n, int depth) {
  if (depth >= kMaxDepth || !(depth == 0 ? eligibleGeometry(n) : eligibleAttribute(n)))
    return false;
  hasher.add(typeid(n).hash_code());
  for (const auto &f : n.fields()) {
    if (!isInput(f)) continue;
    if (f.type == X3DFieldType::SFNode) {
      const FieldRef<NodePtr> child(n, f);
      const bool present = child && *child;
      hasher.add(present);
      if (present && !hashNode(hasher, **child, depth + 1)) return false;
    } else if (f.type == X3DFieldType::MFNode) {
      const FieldRef<std::vector<NodePtr>> children(n, f);
      if (!children) continue;
      hasher.add(children->size());
      for (const auto &child : *children) {
        hasher.add(bool(child));
        if (child && !hashNode(hasher, *child, depth + 1)) return false;
      }
    } else if (!visitDataField(n, f, [&](const auto &v) { hasher.add(v); })) {
      return false;
    }
  }
  return true;
}

bool sameNode(const Node &a, const Node &b);

bool sameChild(const NodePtr &a, const NodePtr &b) {
  if (!a || !b) return !a && !b;
  return a == b || sameNode(*a, *b);
}

// Both trees passed hashNode, so the depth is bounded.
bool sameNode(const Node &a, const Node &b) {
  if (typeid(a) != typeid(b)) return false;
  for (const auto &f : a.fields()) {
    if (!isInput(f)) continue;
    if (f.type == X3DFieldType::SFNode) {
      const FieldRef<NodePtr> x(a, f), y(b, f);
      if (!x || !y || !sameChild(*x, *y)) return false;
    } else if (f.type == X3DFieldType::MFNode) {
      const FieldRef<std::vector<NodePtr>> x(a, f), y(b, f);
      if (!x || !y || x->size() != y->size()) return false;
      for (std::size_t i = 0; i < x->size(); ++i)
        if (!sameChild((*x)[i], (*y)[i])) return false;
    } else {
      bool same = false;
      if (!visitDataField(a, f, [&](const auto &x) {
            visitDataField(b, f, [&](const auto &y) {
              if constexpr (std::is_same_v<decltype(x), decltype(y)>) same = sameValue(x, y);
            });
          }) || !same)
        return false;
    }
  }
  return true;
}

} // namespace

std::optional<std::size_t> hash(const Node &geometry, ValueHashes &values) {
  Hasher hasher(values);
  if (!hashNode(hasher, geometry, 0)) return std::nullopt;
  return hasher.result();
}

bool equal(const Node &a, const Node &b) { return sameNode(a, b); }

} // namespace x3d::runtime::extract::geometry_content
