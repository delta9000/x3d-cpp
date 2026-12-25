// Comparison of two sessions of the same scene for live_edit_fuzz.cpp. Nodes
// compare by their number in each session's own table, and floats that came
// through different transform chains by a tolerance.
#ifndef X3D_LIVE_EDIT_COMPARE_HPP
#define X3D_LIVE_EDIT_COMPARE_HPP

#include "x3d/session.hpp"

#include <any>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::test::live_edit {

using runtime::Aabb;
using runtime::extract::ClipPlaneDesc;
using runtime::extract::LightDesc;
using runtime::extract::LocalFogDesc;
using runtime::Mat4;
using runtime::extract::MaterialDesc;
using runtime::extract::MeshData;
using runtime::extract::PathKey;
using runtime::PickResult;
using runtime::extract::RenderDelta;
using runtime::extract::RenderItem;
using runtime::extract::RenderItemId;
using runtime::extract::SceneExtractor;
using runtime::extract::TextureRef;
using core::FieldInfo;
using core::MFNode;
using core::SFNode;
using core::SFVec3f;
using nodes::X3DNode;
using NodeRef = std::shared_ptr<X3DNode>;

inline const FieldInfo *findField(const X3DNode &node, const std::string &name) {
  for (const auto &field : node.fields())
    if (field.x3dName == name) return &field;
  return nullptr;
}

/// Numbers nodes in the order they are met, which is the same in both sessions.
struct NodeTable {
  std::vector<NodeRef> nodes;
  std::unordered_map<const X3DNode *, long> ids;

  void add(const NodeRef &node) {
    if (!node || !ids.emplace(node.get(), long(nodes.size())).second) return;
    nodes.push_back(node);
    for (const auto &field : node->fields()) {
      if (!field.isNode() || !field.get) continue;
      const std::any value = field.get(*node);
      if (const auto *child = std::any_cast<SFNode>(&value)) add(*child);
      else if (const auto *children = std::any_cast<MFNode>(&value))
        for (const auto &one : *children) add(one);
    }
  }
  long idOf(const X3DNode *node) const {
    const auto it = ids.find(node);
    return it != ids.end() ? it->second : node ? -2 : -1;
  }
  std::string name(long id) const {
    if (id < 0 || id >= long(nodes.size()) || !nodes[id]) return std::to_string(id);
    return std::to_string(id) + nodes[id]->nodeTypeName();
  }
  std::string path(const PathKey &path) const {
    std::string out;
    for (const auto *node : path) out += "/" + name(idOf(node));
    return out;
  }
};

// ---- Placements with every node pointer replaced by a tag made of its number.

inline const X3DNode *tag(const NodeTable &table, const X3DNode *node) {
  return node ? reinterpret_cast<const X3DNode *>((table.idOf(node) + 16) * 16) : nullptr;
}
inline void tagNodes(const NodeTable &table, PathKey &path) {
  for (auto &node : path) node = tag(table, node);
}
inline void tagNodes(const NodeTable &table, TextureRef &texture) {
  texture.sourceNode.reset();
  texture.generatedCube.node = tag(table, texture.generatedCube.node);
  texture.rendered.node = tag(table, texture.rendered.node);
  for (auto &part : texture.multiStages) tagNodes(table, part);
  for (auto &part : texture.cubeFaces) tagNodes(table, part);
  for (auto &part : texture.tex3dSlices) tagNodes(table, part);
}
inline void tagNodes(const NodeTable &table, MaterialDesc &material) {
  for (auto &texture : material.textures) tagNodes(table, texture);
  if (material.backMaterial) tagNodes(table, *material.backMaterial);
}

struct Placement {
  std::string path; // for messages
  RenderItem item;
  std::vector<LightDesc> lights;
  std::optional<LocalFogDesc> fog;
  Aabb box;
};

inline std::vector<Placement> placements(SceneExtractor &extractor, const NodeTable &table) {
  std::vector<Placement> out;
  for (const auto id : extractor.placementOrder()) {
    Placement p{table.path(extractor.item(id).path), extractor.item(id), {}, {}, extractor.localBounds(id)};
    tagNodes(table, p.item.path);
    tagNodes(table, p.item.material);
    p.item.renderedTexture = tag(table, p.item.renderedTexture);
    for (std::size_t i = 0; i < p.item.clipPlanes.size; ++i)
      p.item.clipPlanes.items[i].node = tag(table, p.item.clipPlanes.items[i].node);
    for (const auto index : extractor.lightsOf(id)) {
      LightDesc light = extractor.snapshotLights().at(index);
      tagNodes(table, light.path);
      tagNodes(table, light.scopePath);
      light.node = tag(table, light.node);
      light.scopeRoot = tag(table, light.scopeRoot);
      p.lights.push_back(std::move(light));
    }
    if (p.item.localFog >= 0) {
      p.fog = extractor.snapshotLocalFogs().at(std::size_t(p.item.localFog));
      tagNodes(table, p.fog->scopePath);
      p.fog->scopeRoot = tag(table, p.fog->scopeRoot);
    }
    out.push_back(std::move(p));
  }
  return out;
}

// ---- Differences, "" when there is none.

inline bool near(float a, float b, float tolerance) {
  return a == b || std::fabs(a - b) <= tolerance * (1 + std::fabs(b)) || (std::isnan(a) && std::isnan(b));
}
inline float distance(const SFVec3f &a, const SFVec3f &b) {
  return std::fabs(a.x - b.x) + std::fabs(a.y - b.y) + std::fabs(a.z - b.z);
}
inline bool near(const Mat4 &a, const Mat4 &b) {
  float largest = 1;
  for (const float value : b.m) largest = std::max(largest, std::fabs(value));
  for (int i = 0; i < 16; ++i)
    if (!(std::fabs(a.m[i] - b.m[i]) <= 1e-5f * largest) && !(std::isnan(a.m[i]) && std::isnan(b.m[i]))) return false;
  return true;
}
inline bool near(const Aabb &a, const Aabb &b, float tolerance) {
  if (a.empty || b.empty) return a.empty == b.empty;
  const float size = std::fabs(b.min.x) + std::fabs(b.min.y) + std::fabs(b.min.z) + std::fabs(b.max.x) +
                     std::fabs(b.max.y) + std::fabs(b.max.z);
  return !(distance(a.min, b.min) + distance(a.max, b.max) > tolerance * (1 + size));
}

template <class T> bool sameBytes(const std::vector<T> &a, const std::vector<T> &b) {
  return a.size() == b.size() && (a.empty() || !std::memcmp(a.data(), b.data(), a.size() * sizeof(T)));
}
template <class T> bool sameSets(const std::vector<std::vector<T>> &a, const std::vector<std::vector<T>> &b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i)
    if (!sameBytes(a[i], b[i])) return false;
  return true;
}

inline std::string meshDifference(const MeshData &a, const MeshData &b) {
#define X3D_SAME(field)                                                                                                \
  if (!sameBytes(a.field, b.field))                                                                                    \
    return "mesh " #field " (" + std::to_string(a.field.size()) + " and " + std::to_string(b.field.size()) + ")";
  X3D_SAME(positions)
  X3D_SAME(indices)
  X3D_SAME(normals)
  X3D_SAME(tangents)
  X3D_SAME(texcoords)
  X3D_SAME(texcoords3)
  X3D_SAME(colors)
  X3D_SAME(fogDepths)
  X3D_SAME(latticeIndex)
  X3D_SAME(sourceCoordIndex)
  X3D_SAME(sourceNormalIndex)
  if (a.splats.has_value() != b.splats.has_value()) return "mesh splats";
  if (a.splats) {
    X3D_SAME(splats->scales)
    X3D_SAME(splats->rotations)
    X3D_SAME(splats->opacities)
    X3D_SAME(splats->sh)
    if (a.splats->shDegree != b.splats->shDegree || a.splats->linearColor != b.splats->linearColor)
      return "mesh splat flags";
  }
#undef X3D_SAME
  if (!sameSets(a.texcoordSets, b.texcoordSets) || !sameSets(a.texcoordSets3, b.texcoordSets3)) return "mesh texcoord sets";
  if (a.vertexAttributes.size() != b.vertexAttributes.size()) return "mesh attribute count";
  for (std::size_t i = 0; i < a.vertexAttributes.size(); ++i)
    if (a.vertexAttributes[i].name != b.vertexAttributes[i].name ||
        !sameBytes(a.vertexAttributes[i].values, b.vertexAttributes[i].values))
      return "mesh attributes";
  if (a.topology != b.topology || a.ccw != b.ccw || a.solid != b.solid || a.hasNormals != b.hasNormals ||
      a.hasTangents != b.hasTangents || a.hasColors != b.hasColors || a.colorsHaveAlpha != b.colorsHaveAlpha ||
      a.isGlyphMesh != b.isGlyphMesh || a.atlas != b.atlas || a.droppedForSize != b.droppedForSize)
    return "mesh flags";
  return "";
}

inline bool sameLight(LightDesc a, const LightDesc &b) {
  if (!near(a.worldToFalloff, b.worldToFalloff)) return false;
  a.worldToFalloff = b.worldToFalloff;
  const auto snap = [](SFVec3f &to, const SFVec3f &from) {
    if (distance(to, from) < 1e-4f * (1 + distance(from, {}))) to = from;
  };
  snap(a.worldDirection, b.worldDirection);
  snap(a.worldLocation, b.worldLocation);
  snap(a.attenuation, b.attenuation);
  if (near(a.radius, b.radius, 1e-4f)) a.radius = b.radius;
  return a == b;
}

inline bool sameFog(LocalFogDesc a, const LocalFogDesc &b) {
  if (!near(a.worldToFogDistance, b.worldToFogDistance)) return false;
  a.worldToFogDistance = b.worldToFogDistance;
  if (near(a.visibilityRange, b.visibilityRange, 1e-4f)) a.visibilityRange = b.visibilityRange;
  return a == b;
}

inline std::string placementDifference(const Placement &p, const Placement &q) {
  const RenderItem &a = p.item, &b = q.item;
  if (!near(a.worldTransform, b.worldTransform)) return "world transform";
  if (const auto mesh = meshDifference(*a.mesh, *b.mesh); !mesh.empty()) return mesh;
  if (!(a.material == b.material)) return "material";
  if (a.shaderProgram.has_value() != b.shaderProgram.has_value()) return "shader";
  if (bool(a.volume) != bool(b.volume)) return "volume";
  if (a.skin.has_value() != b.skin.has_value()) return "skin";
  if (p.lights.size() != q.lights.size()) return "light count";
  for (std::size_t i = 0; i < p.lights.size(); ++i)
    if (!sameLight(p.lights[i], q.lights[i])) return "light";
  if (p.fog.has_value() != q.fog.has_value() || (p.fog && !sameFog(*p.fog, *q.fog))) return "local fog";
  if (a.clipPlanes.size != b.clipPlanes.size) return "clip plane count";
  for (std::size_t i = 0; i < a.clipPlanes.size; ++i) {
    const auto &x = a.clipPlanes.items[i], &y = b.clipPlanes.items[i];
    const auto &v = x.planeWorld, &w = y.planeWorld;
    if (x.node != y.node || distance({v.x, v.y, v.z}, {w.x, w.y, w.z}) > 1e-3f || !near(v.w, w.w, 1e-3f))
      return "clip plane";
  }
  if (a.beyondVisibilityLimit != b.beyondVisibilityLimit) return "visibility limit";
  if (a.layer != b.layer) return "layer";
  if (!(a.viewport == b.viewport)) return "viewport";
  if (!(a.clip == b.clip)) return "clip rectangle";
  if (a.castShadow != b.castShadow) return "castShadow";
  if (a.renderedTexture != b.renderedTexture) return "rendered texture";
  if (a.role != b.role) return "role";
  // A particle system's box follows its simulation, which started at another time.
  if (!a.particles && !near(p.box, q.box, 1e-5f)) return "local bounds";
  return "";
}

inline std::string feedDifference(const std::vector<Placement> &a, const std::vector<Placement> &b) {
  for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
    if (a[i].item.path != b[i].item.path) return "placement " + a[i].path + " in place of " + b[i].path;
    if (const auto what = placementDifference(a[i], b[i]); !what.empty()) return what + " of " + a[i].path;
  }
  if (a.size() != b.size()) return std::to_string(a.size()) + " placements, not " + std::to_string(b.size());
  return "";
}

inline std::string pickDifference(const PickResult &a, const NodeTable &aNodes, const PickResult &b,
                                  const NodeTable &bNodes, bool triangles) {
  const auto pathA = aNodes.path(a.path), pathB = bNodes.path(b.path);
  if (a.hit != b.hit) return a.hit ? "hits " + pathA : "misses " + pathB;
  if (!a.hit) return "";
  if (!near(a.distance, b.distance, 1e-4f))
    return "hits " + pathA + " at " + std::to_string(a.distance) + ", not " + pathB + " at " + std::to_string(b.distance);
  // Two surfaces at almost the same distance may change places.
  if (pathA != pathB) return a.distance == b.distance ? "hits " + pathA + ", not " + pathB : "";
  if (aNodes.idOf(a.node) != bNodes.idOf(b.node) || aNodes.idOf(a.geometry) != bNodes.idOf(b.geometry))
    return "names another node on " + pathA;
  if (a.triangleIndex != b.triangleIndex) return triangles ? "hits another triangle of " + pathA : "";
  if (distance(a.normal, b.normal) > 1e-2f) return "has another normal on " + pathA;
  if (std::fabs(a.texCoord.x - b.texCoord.x) + std::fabs(a.texCoord.y - b.texCoord.y) > 1e-2f)
    return "has another texture coordinate on " + pathA;
  return "";
}

/// A host's copy of the render feed, updated from deltas alone.
class HostCopy {
public:
  /// Applies `delta`, then says how the copy differs from the extractor.
  std::string apply(SceneExtractor &extractor, const RenderDelta &delta) {
    for (const auto id : delta.removed)
      if (!items_.erase(id)) return "removes an item that is not live";
    for (const auto id : delta.added)
      if (!items_.emplace(id, extractor.item(id)).second) return "adds an item that is live";
    for (const auto *updated : {&delta.updatedTransform, &delta.updatedGeometry, &delta.updatedMaterial})
      for (const auto id : *updated)
        if (!items_.contains(id)) return "updates an item that is not live";
    for (const auto id : delta.updatedTransform) items_.at(id).worldTransform = extractor.item(id).worldTransform;
    for (const auto id : delta.updatedGeometry) {
      auto &mine = items_.at(id);
      const auto &now = extractor.item(id);
      mine.mesh = now.mesh;
      mine.geometry = now.geometry;
      mine.geometry_ext = now.geometry_ext;
    }
    for (const auto id : delta.updatedMaterial) {
      auto &mine = items_.at(id);
      mine.material = extractor.item(id).material;
      mine.shaderProgram = extractor.item(id).shaderProgram;
    }
    if (delta.lightsChanged) {
      lights_.clear();
      for (const auto &[id, item] : items_) lights_[id] = extractor.lightsOf(id);
    } else {
      for (const auto id : delta.added) lights_[id] = extractor.lightsOf(id);
    }
    return difference(extractor);
  }

private:
  std::string difference(SceneExtractor &extractor) {
    const auto &order = extractor.placementOrder();
    if (order.size() != items_.size()) return "leaves another number of items";
    std::map<std::pair<const X3DNode *, std::uint32_t>, const MeshData *> meshes;
    for (const auto id : order) {
      const auto found = items_.find(id);
      if (found == items_.end()) return "leaves out an item";
      const auto &mine = found->second;
      const auto &now = extractor.item(id);
      if (mine.path != now.path) return "keeps a stale path";
      if (!(mine.worldTransform == now.worldTransform) && !std::isnan(now.worldTransform.m[0]))
        return "keeps a stale transform";
      if (mine.mesh != now.mesh || !(mine.geometry == now.geometry)) return "keeps a stale mesh";
      if (!(mine.material == now.material)) return "keeps a stale material";
      if (mine.shaderProgram != now.shaderProgram) return "keeps a stale shader";
      if (mine.layer != now.layer || !(mine.viewport == now.viewport) || !(mine.clip == now.clip) ||
          mine.castShadow != now.castShadow || mine.beyondVisibilityLimit != now.beyondVisibilityLimit ||
          mine.localFog != now.localFog || mine.role != now.role)
        return "keeps a stale property";
      if (mine.clipPlanes.size != now.clipPlanes.size) return "keeps stale clip planes";
      for (std::size_t i = 0; i < now.clipPlanes.size; ++i)
        if (std::memcmp(&mine.clipPlanes.items[i], &now.clipPlanes.items[i], sizeof(ClipPlaneDesc)))
          return "keeps stale clip planes";
      if (lights_[id] != extractor.lightsOf(id)) return "keeps stale lights";
      const auto *&mesh = meshes[{now.geometry.node, now.geometry.contentVersion}];
      if (mesh && mesh != now.mesh.get()) return "gives two meshes the same geometry id";
      mesh = now.mesh.get();
    }
    return "";
  }

  std::map<RenderItemId, RenderItem> items_;
  std::map<RenderItemId, std::vector<std::size_t>> lights_;
};

} // namespace x3d::test::live_edit

#endif
