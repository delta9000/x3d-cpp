#include "PlacementTraversal.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "Layering.hpp"
#include "NodeKind.hpp"
#include "SceneEdge.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/HAnimJoint.hpp"

#include <algorithm>
#include <array>
#include <typeinfo>
#include <unordered_set>

namespace x3d::runtime {

void visitPlacementChildren(
    const X3DNode &n, const Mat4 &here, const extract::PathKey &path, const SFVec3f &eye,
    const ForcedLodLevels &levels, bool emitCollisionProxies, const Scene::InlineScenes &inlines,
    const PlacementVisitor &visit) {
  const std::string type = n.nodeTypeName();
  const std::string_view t = type;
  if (t == "Switch" || t == "LOD") {
    auto child = traversedChild(n, here, eye, &levels, path);
    visit(child.get(), PlacementBranch::Selection);
    return;
  }

  if (t == "LayerSet") {
    const auto layers = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
        n, "layers", {});
    // §35.4.2: ordinal k >= 1 is the k-th entry of `layers` (0 is the content
    // outside the LayerSet). Entries absent from `order` are not rendered and
    // out-of-range ordinals are ignored. A repeated ordinal draws the layer
    // again: that is a second layers() entry, not a second set of placements.
    std::vector<const X3DNode *> walked;
    for (int ordinal : geombounds::getField<std::vector<int>>(n, "order", {0})) {
      if (ordinal < 1 || static_cast<std::size_t>(ordinal) > layers.size()) continue;
      const X3DNode *layer = layers[static_cast<std::size_t>(ordinal - 1)].get();
      if (!layer || std::find(walked.begin(), walked.end(), layer) != walked.end()) continue;
      walked.push_back(layer);
      visit(layer, PlacementBranch::Ordered);
    }
    return;
  }

  if (t == "HAnimHumanoid") {
    // X3D §26.3.2: reference lists are not visual placements.
    for (const auto &child : geombounds::getField<layering::NodeList>(n, "skeleton", {}))
      if (child) visit(child.get(), PlacementBranch::Ordered);
    for (const auto &child : geombounds::getField<layering::NodeList>(n, "skin", {}))
      if (child) visit(child.get(), PlacementBranch::Skin);
    return;
  }

  // Generic pass-through grouping recursion (Group/Transform/Anchor/Billboard/
  // Collision/StaticGroup/...): every SFNode + MFNode field slot. Gated to node
  // slots only (never metadata scalars); inputOnly slots have no getter.
  // A child listed twice (DEF + USE siblings) has one PathKey: one placement.
  // Skipping the repeat also keeps nested repeats from multiplying the walk.
  // Most placements have only a few children. Use the hash set for wider
  // nodes so duplicate detection stays linear in the number of children.
  std::array<const X3DNode *, 4> firstChildren;
  std::size_t childCount = 0;
  std::unordered_set<const X3DNode *> walkedChildren;
  const auto visitChild = [&](const FieldInfo &f, const SFNode &c) {
    if (!c) return;
    // §32.4.2: CADFace.shape accepts only Shape|LOD|Transform; a
    // non-conforming node in that slot is not part of the visual scene.
    if (t == "CADFace" && f.x3dName == "shape") {
      const std::string ct = c->nodeTypeName();
      if (ct != "Shape" && ct != "LOD" && ct != "Transform") return;
    }
    if (c->nodeTypeName() != "ClipPlane") {
      if (childCount < firstChildren.size()) {
        const auto end = firstChildren.begin() + childCount;
        if (std::find(firstChildren.begin(), end, c.get()) != end) return;
        firstChildren[childCount++] = c.get();
      } else {
        if (walkedChildren.empty())
          walkedChildren.insert(firstChildren.begin(), firstChildren.end());
        if (!walkedChildren.insert(c.get()).second) return;
      }
    }
    visit(c.get(), PlacementBranch::Child);
  };
  forEachInlineChild(inlines, n, visitChild);
  for (const auto &f : n.fields()) {
    if (f.type != X3DFieldType::SFNode && f.type != X3DFieldType::MFNode) continue;
    // emitCollisionProxies also emits the rigid body model's collidables, as
    // proxies. A RenderedTexture's scene is walked on its own (snapshot()).
    const SceneEdge edge = sceneEdge(n, f);
    if (edge != SceneEdge::Placed && (edge != SceneEdge::Physics || !emitCollisionProxies)) continue;
    if (f.type == X3DFieldType::SFNode) {
      if (const FieldRef<SFNode> child(n, f); child) visitChild(f, *child);
    } else {
      if (const FieldRef<MFNode> children(n, f); children)
        for (const auto &child : *children) visitChild(f, child);
    }
  }
}

bool zeroScale(const X3DNode *n) {
  const auto anyZero = [](const SFVec3f &s) { return s.x == 0.0f || s.y == 0.0f || s.z == 0.0f; };
  // An animated character marks every joint each tick.
  if (n && typeid(*n) == typeid(nodes::HAnimJoint))
    return anyZero(x3d::core::nodeCast<const nodes::HAnimJoint>(*n).getScale());
  if (!TransformSystem::isTransform(n) || !geombounds::hasField(*n, "scale")) return false;
  return anyZero(geombounds::getField<SFVec3f>(*n, "scale", SFVec3f{1.0f, 1.0f, 1.0f}));
}

const X3DNode *displacingCoordOwner(const X3DNode *geom, const extract::PathKey &path) {
  for (auto it = path.rbegin(); it != path.rend(); ++it) {
    const std::string type = (*it)->nodeTypeName();
    if (type == "HAnimJoint") return nullptr;
    if (type == "HAnimHumanoid") {
      auto coord = geombounds::getNode(**it, "skinCoord");
      return coord && coord == geombounds::getNode(*geom, "coord") &&
                     geombounds::getNode(**it, "skinBindingCoords")
                 ? *it : nullptr;
    }
    if (type != "HAnimSegment" && type != "HAnimSite") continue;
    auto coord = geombounds::getNode(**it, "coord");
    return coord && coord == geombounds::getNode(*geom, "coord") ? *it : nullptr;
  }
  return nullptr;
}

const X3DNode *displacedCoordOwner(const X3DNode *geom, const extract::PathKey &path) {
  if (std::ranges::none_of(path, [](const X3DNode *n) { return hasNodeKind(n, kKindDisplacerOwner); }))
    return nullptr;
  const X3DNode *owner = displacingCoordOwner(geom, path);
  if (!owner || !hasNodeKind(owner, kKindDisplacerOwner)) return nullptr;
  return geombounds::getField<MFNode>(*owner, "displacers", {}).empty() ? nullptr : owner;
}

} // namespace x3d::runtime
