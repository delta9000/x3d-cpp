#include "scene_extractor/GeometryContent.hpp"

#include "FieldValueVisit.hpp"
#include "x3d/nodes/Color.hpp"
#include "x3d/nodes/ColorRGBA.hpp"
#include "x3d/nodes/Coordinate.hpp"
#include "x3d/nodes/CoordinateDouble.hpp"
#include "x3d/nodes/ElevationGrid.hpp"
#include "x3d/nodes/Extrusion.hpp"
#include "x3d/nodes/FloatVertexAttribute.hpp"
#include "x3d/nodes/FogCoordinate.hpp"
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
#include "x3d/nodes/PointSet.hpp"
#include "x3d/nodes/QuadSet.hpp"
#include "x3d/nodes/TextureCoordinate.hpp"
#include "x3d/nodes/TextureCoordinate3D.hpp"
#include "x3d/nodes/TextureCoordinate4D.hpp"
#include "x3d/nodes/TextureCoordinateGenerator.hpp"
#include "x3d/nodes/TriangleFanSet.hpp"
#include "x3d/nodes/TriangleSet.hpp"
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

// Geometry, then attribute node; MultiTextureCoordinate adds one more level.
constexpr int kMaxDepth = 3;

template <class... T> bool exactly(const Node &n) { return ((typeid(n) == typeid(T)) || ...); }

bool eligibleGeometry(const Node &n) {
  using namespace x3d::nodes;
  return exactly<IndexedFaceSet, IndexedTriangleSet, IndexedTriangleFanSet,
                 IndexedTriangleStripSet, IndexedQuadSet, TriangleSet, TriangleFanSet,
                 TriangleStripSet, QuadSet, ElevationGrid, Extrusion, IndexedLineSet, LineSet,
                 PointSet>(n);
}

bool eligibleAttribute(const Node &n) {
  using namespace x3d::nodes;
  return exactly<Coordinate, CoordinateDouble, Normal, Color, ColorRGBA, TextureCoordinate,
                 TextureCoordinate3D, TextureCoordinate4D, MultiTextureCoordinate,
                 TextureCoordinateGenerator, FogCoordinate, FloatVertexAttribute,
                 Matrix3VertexAttribute, Matrix4VertexAttribute>(n);
}

// Outputs and event sinks hold no mesh input.
bool isInput(const x3d::core::FieldInfo &f) {
  return f.get && f.access != x3d::core::AccessType::OutputOnly &&
         f.access != x3d::core::AccessType::InputOnly;
}

std::string_view bytesOf(const void *data, std::size_t size) {
  return {static_cast<const char *>(data), size};
}

// Value bytes, so equality keeps signed zeros and NaN payloads distinct.
void mixValue(std::size_t &seed, std::string_view bytes) {
  seed ^= std::hash<std::string_view>{}(bytes) + 0x9e3779b97f4a7c15ull + (seed << 6) + (seed >> 2);
}

template <class T> void hashValue(std::size_t &seed, const T &v) {
  static_assert(std::is_trivially_copyable_v<T>);
  mixValue(seed, bytesOf(&v, sizeof v));
}
void hashValue(std::size_t &seed, const std::string &v) { mixValue(seed, v); }
void hashValue(std::size_t &seed, const x3d::core::SFImage &v) {
  hashValue(seed, v.width);
  hashValue(seed, v.height);
  hashValue(seed, v.numComponents);
  mixValue(seed, bytesOf(v.data.data(), v.data.size()));
}
void hashValue(std::size_t &seed, const std::vector<bool> &v) {
  mixValue(seed, std::to_string(std::hash<std::vector<bool>>{}(v)));
}
template <class T> void hashValue(std::size_t &seed, const std::vector<T> &v) {
  if constexpr (std::is_trivially_copyable_v<T>) {
    mixValue(seed, bytesOf(v.data(), v.size() * sizeof(T)));
  } else {
    hashValue(seed, v.size());
    for (const auto &e : v) hashValue(seed, e);
  }
}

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
    return a.empty() || std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0;
  } else {
    for (std::size_t i = 0; i < a.size(); ++i)
      if (!sameValue(a[i], b[i])) return false;
    return true;
  }
}

bool hashNode(std::size_t &seed, const Node &n, int depth) {
  if (depth >= kMaxDepth || !(depth == 0 ? eligibleGeometry(n) : eligibleAttribute(n)))
    return false;
  hashValue(seed, typeid(n).hash_code());
  for (const auto &f : n.fields()) {
    if (!isInput(f)) continue;
    if (f.type == X3DFieldType::SFNode) {
      const FieldRef<NodePtr> child(n, f);
      const bool present = child && *child;
      hashValue(seed, present);
      if (present && !hashNode(seed, **child, depth + 1)) return false;
    } else if (f.type == X3DFieldType::MFNode) {
      const FieldRef<std::vector<NodePtr>> children(n, f);
      if (!children) continue;
      hashValue(seed, children->size());
      for (const auto &child : *children) {
        hashValue(seed, bool(child));
        if (child && !hashNode(seed, *child, depth + 1)) return false;
      }
    } else if (!visitDataField(n, f, [&](const auto &v) { hashValue(seed, v); })) {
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

std::optional<std::size_t> hash(const Node &geometry) {
  std::size_t seed = 0;
  if (!hashNode(seed, geometry, 0)) return std::nullopt;
  return seed;
}

bool equal(const Node &a, const Node &b) { return sameNode(a, b); }

} // namespace x3d::runtime::extract::geometry_content
