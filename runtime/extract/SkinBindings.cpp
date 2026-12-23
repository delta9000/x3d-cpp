#include "extract/scene_extractor/SkinBindings.hpp"
#include "FieldRead.hpp"
#include "GeometryFields.hpp"
#include "TransformSystem.hpp"
#include "x3d/nodes/HAnimJoint.hpp"

#include <algorithm>
#include <iterator>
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

void SkinBindings::watch(const X3DNode *humanoid) {
  auto add = [&](auto &deps, const X3DNode *node) {
    if (!node) return;
    auto &owners = deps[node];
    if (std::find(owners.begin(), owners.end(), humanoid) == owners.end())
      owners.push_back(humanoid);
  };
  // ISO/IEC 19775-1 §26.3.1: displacer payload edits change the binding;
  // weight is evaluated as live pose state.
  auto addDisplacer = [&](const X3DNode *d) {
    add(poseDeps_, d);
    add(bindingDeps_, d);
    displacerInputs_[d] = {geombounds::getField<MFInt32>(*d, "coordIndex", {}),
                           geombounds::getField<MFVec3f>(*d, "displacements", {})};
  };
  add(bindingDeps_, humanoid);
  for (const char *field : {"skinCoord", "skinNormal", "skinBindingCoords", "skinBindingNormals"})
    add(bindingDeps_, geombounds::getNode(*humanoid, field).get());
  std::unordered_set<const X3DNode *> visited;
  auto visit = [&](auto &&self, const X3DNode *node) -> void {
    if (!node || !visited.insert(node).second) return;
    if (TransformSystem::isTransform(node)) add(poseDeps_, node);
    // compileBinding() finds a joint below any node that has children.
    if (findField(*node, "children")) add(bindingDeps_, node);
    if (dynamic_cast<const nodes::HAnimJoint *>(node) != nullptr)
      bindFrames_[node] = bindFrame(*node);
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
    if (d) addDisplacer(d.get());
}

void SkinBindings::clearWatches() {
  poseDeps_.clear();
  bindingDeps_.clear();
  bindFrames_.clear();
  displacerInputs_.clear();
}

void SkinBindings::dropUnwatched() {
  std::erase_if(bindings_, [&](const auto &entry) {
    if (bindingDeps_.contains(entry.first)) return false;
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
  if (bindingDeps_.empty()) return changed; // watch() indexes every humanoid.
  const auto &dirty = ctx.dirtyTracker();
  for (const X3DNode *node : dirty.changedNodes()) {
    const unsigned flags = dirty.flags(node);
    if (flags & (DirtyLocalTransform | DirtyField | DirtyChildren))
      if (auto it = poseDeps_.find(node); it != poseDeps_.end())
        changed.insert(it->second.begin(), it->second.end());
    bool bindingChanged = flags & (DirtyField | DirtyChildren);
    if (auto frame = bindFrames_.find(node);
        frame != bindFrames_.end() && (flags & DirtyLocalTransform)) {
      const auto current = bindFrame(*node);
      bindingChanged = bindingChanged || current != frame->second;
      frame->second = current;
    }
    if (auto payload = displacerInputs_.find(node);
        payload != displacerInputs_.end() && bindingChanged) {
      auto current = std::pair{
          geombounds::getField<MFInt32>(*node, "coordIndex", {}),
          geombounds::getField<MFVec3f>(*node, "displacements", {})};
      bindingChanged = current != payload->second;
      payload->second = std::move(current);
    }
    if (bindingChanged)
      if (auto it = bindingDeps_.find(node); it != bindingDeps_.end())
        for (const X3DNode *humanoid : it->second) {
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
