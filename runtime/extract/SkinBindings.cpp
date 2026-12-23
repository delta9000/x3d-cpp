#include "extract/scene_extractor/SkinBindings.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/HAnimDisplacer.hpp"
#include "x3d/nodes/HAnimJoint.hpp"

#include <algorithm>
#include <iterator>
#include <typeinfo>
#include <utility>

namespace x3d::runtime::extract {

std::shared_ptr<const hanim::SkinBinding> SkinBindings::binding(
    const X3DNode *humanoid, const geo::GeoProjection &projection) {
  auto &binding = bindings_[humanoid];
  if (!binding) binding = std::make_shared<const hanim::SkinBinding>(
      hanim::compileBinding(*humanoid, projection));
  return binding;
}

// Every animated joint reports DirtyLocalTransform. Only these two transform
// fields affect its bind frame, and generated joints expose them directly.
static std::pair<SFVec3f, SFRotation> bindFrame(const X3DNode &node) {
  if (typeid(node) == typeid(nodes::HAnimJoint)) {
    const auto &joint = x3d::core::nodeCast<const nodes::HAnimJoint>(node);
    return {joint.getCenter(), joint.getScaleOrientation()};
  }
  return {geombounds::getField<SFVec3f>(node, "center", {}),
          geombounds::getField<SFRotation>(node, "scaleOrientation", {0,0,1,0})};
}

// Bring a displacer's stored payload up to date, and say whether it differed.
static bool updatePayload(const X3DNode &node, std::pair<MFInt32, MFVec3f> &payload) {
  const auto update = [&](const MFInt32 &index, const MFVec3f &displacements) {
    if (index == payload.first && displacements == payload.second) return false;
    payload = {index, displacements};
    return true;
  };
  if (typeid(node) == typeid(nodes::HAnimDisplacer)) {
    const auto &displacer = x3d::core::nodeCast<const nodes::HAnimDisplacer>(node);
    return update(displacer.getCoordIndex(), displacer.getDisplacements());
  }
  return update(geombounds::getField<MFInt32>(node, "coordIndex", {}),
                geombounds::getField<MFVec3f>(node, "displacements", {}));
}

void SkinBindings::watch(const X3DNode *humanoid) {
  auto add = [&](Owners Watch::*list, const X3DNode *node) {
    if (!node) return;
    auto &owners = watches_[node].*list;
    if (std::find(owners.begin(), owners.end(), humanoid) == owners.end())
      owners.push_back(humanoid);
  };
  // ISO/IEC 19775-1 §26.3.1: displacer payload edits change the binding;
  // weight is evaluated as live pose state.
  auto addDisplacer = [&](const X3DNode *d) {
    if (!d) return;
    add(&Watch::pose, d);
    add(&Watch::binding, d);
    watches_[d].displacer = {geombounds::getField<MFInt32>(*d, "coordIndex", {}),
                             geombounds::getField<MFVec3f>(*d, "displacements", {})};
  };
  add(&Watch::binding, humanoid);
  for (const char *field : {"skinCoord", "skinNormal", "skinBindingCoords", "skinBindingNormals"})
    add(&Watch::binding, geombounds::getNode(*humanoid, field).get());
  std::unordered_set<const X3DNode *> visited;
  auto visit = [&](auto &&self, const X3DNode *node) -> void {
    if (!node || !visited.insert(node).second) return;
    if (TransformSystem::isTransform(node)) add(&Watch::pose, node);
    // compileBinding() finds a joint below any node that has children.
    if (findField(*node, "children")) add(&Watch::binding, node);
    if (dynamic_cast<const nodes::HAnimJoint *>(node) != nullptr)
      watches_[node].bindFrame = bindFrame(*node);
    forEachChildNode(*node, [&](const FieldInfo &field, const std::shared_ptr<X3DNode> &child) {
      if (field.x3dName == "displacers" && dynamic_cast<const nodes::HAnimJoint *>(node) != nullptr)
        addDisplacer(child.get());
      if (field.x3dName == "children" || field.x3dName == "displacers" ||
          field.x3dName == "skeleton") self(self, child.get());
    });
  };
  for (const char *field : {"skeleton", "joints"}) {
    auto nodes = geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(*humanoid, field, {});
    for (const auto &node : nodes) visit(visit, node.get());
  }
  // X3D 4.1 HAnimHumanoid.displacers deform skinCoord like Joint displacers.
  for (const auto &d : geombounds::getField<std::vector<std::shared_ptr<X3DNode>>>(
           *humanoid, "displacers", {}))
    addDisplacer(d.get());
}

void SkinBindings::clearWatches() {
  watches_.clear();
}

void SkinBindings::dropUnwatched() {
  std::erase_if(bindings_, [&](const auto &entry) {
    const auto it = watches_.find(entry.first);
    if (it != watches_.end() && std::ranges::count(it->second.binding, entry.first) > 0) return false;
    ++versions_[entry.first];
    return true;
  });
}

std::unordered_set<const X3DNode *> SkinBindings::takeChanges(const X3DExecutionContext &ctx) {
  std::unordered_set<const X3DNode *> changed;
  const auto gen = ctx.tickGeneration();
  if (syncedTick_ == gen) return changed;
  // The changes of a tick that was never read are gone, so any binding can be stale.
  if (ctx.droppedDirtyGeneration() > syncedTick_) recompile();
  syncedTick_ = gen;
  if (watches_.empty()) return changed; // watch() indexes every humanoid.
  const auto &dirty = ctx.dirtyTracker();
  for (const auto [node, flags] : dirty.changes()) {
    if (!(flags & (DirtyLocalTransform | DirtyField | DirtyChildren))) continue;
    const auto it = watches_.find(node);
    if (it == watches_.end()) continue;
    Watch &watch = it->second;
    changed.insert(watch.pose.begin(), watch.pose.end());
    bool bindingChanged = flags & (DirtyField | DirtyChildren);
    if (watch.bindFrame && (flags & DirtyLocalTransform)) {
      const auto current = bindFrame(*node);
      bindingChanged = bindingChanged || current != *watch.bindFrame;
      *watch.bindFrame = current;
    }
    // An animated weight marks the field-level flag too: compare the payload.
    if (watch.displacer && bindingChanged) bindingChanged = updatePayload(*node, *watch.displacer);
    if (bindingChanged)
      for (const X3DNode *humanoid : watch.binding) {
        bindings_.erase(humanoid);
        changed.insert(humanoid);
      }
  }
  for (const X3DNode *humanoid : changed) ++versions_[humanoid];
  return changed;
}

void SkinBindings::recompile() {
  for (const auto &entry : std::exchange(bindings_, {})) ++versions_[entry.first];
}

void SkinBindings::prune(const std::unordered_set<const X3DNode *> &live) {
  for (auto it = bindings_.begin(); it != bindings_.end();)
    it = it->first && !live.count(it->first) ? bindings_.erase(it) : std::next(it);
}

} // namespace x3d::runtime::extract
