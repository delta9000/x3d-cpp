#ifndef X3D_RUNTIME_EXECUTION_CONTEXT_DETAIL_HPP
#define X3D_RUNTIME_EXECUTION_CONTEXT_DETAIL_HPP

#include "FieldListeners.hpp"
#include "HostViews.hpp"
#include "ProtoInterfaces.hpp"
#include "X3DExecutionContext.hpp"
#include "BindingSystem.hpp"
#include "BoundsSystem.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "PickSystem.hpp"
#include "TransformSystem.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <typeinfo>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime {

struct X3DExecutionContext::InitialTree {
  bool spatialForest = true;
  bool mounting = false;
  bool incremental = false;
  bool reusable = false;
  std::unordered_set<const std::type_info *> checkedTypes;
  std::size_t mounts = 0;
  std::vector<SceneTreeEntry> placements;
  std::optional<std::vector<X3DNode *>> bindables;
  std::vector<X3DNode *> order;
};

// The systems share the context's projection and the picker borrows the views' forced LOD table.
struct X3DExecutionContext::State {
  State(const std::shared_ptr<const geo::GeoProjection> &projection,
        extract::nurbs::NurbsWeightMode weightMode);

  // Its values can own nodes, so it outlives the systems below.
  ProtoInterfaces protoInterfaces_;

  NodeRefs nodeRefs_;      // weak references from the last membership walk
  std::unordered_multimap<const X3DNode *, const X3DNode *> staticInstancePeers_;
  std::vector<Scene::ProtoPeerPlacement> protoPeerPlacements_;
  bool synchronizingScene_ = false;
  bool resyncScene_ = false;
  // The scene nodes that name each node, possibly repeated. Built by the first edit that
  // drops a node, kept by child edits, and discarded by any other change.
  std::unordered_map<const X3DNode *, std::vector<const X3DNode *>> parents_;
  bool parentsValid_ = false;
  void addParent(const X3DNode *child, const X3DNode *parent) {
    auto &parents = parents_[child];
    if (parents.empty() || parents.back() != parent) parents.push_back(parent);
  }
  void removeParent(const X3DNode *child, const X3DNode *parent) {
    if (const auto known = parents_.find(child); known != parents_.end()) std::erase(known->second, parent);
  }
  void discardParents() {
    if (std::exchange(parentsValid_, false)) parents_.clear();
  }
  NodeRefs parkedRoutes_;  // removed nodes whose ROUTEs stay until they die
  std::size_t parkedPurgeAt_ = 0; // parkedRoutes_ size that triggers the next scan
  std::size_t loosePurgeAt_ = 0;  // cascade_.loose_ size that triggers the next scan
  std::unordered_set<const X3DNode *> pendingDetach_;

  TransformSystem transforms_;
  BoundsSystem bounds_;
  BindingSystem bindings_;
  HostViews hostViews_;
  PickSystem pick_;
  PointerState pointer_;      // latest state, written by the host
  PointerState pointerTick_;  // the state this tick's systems see
  KeyState keys_;
  std::optional<Mat4> viewerWorldPose_; // host-owned absolute camera override
  HeadPose head_;
  layout::Surface surface_; // §36 drawing surface
  // Private default cameras are created on demand by navigation. They have
  // no scene identity and never occupy a binding stack.
  std::unordered_map<const X3DNode *, std::unique_ptr<X3DNode>> defaultViewpoints_;
  std::unordered_map<const X3DNode *, ViewpointOffset> offsets_; // per-viewpoint user offset
  ViewpointMarks viewpointMarks_;
  bool pointerConsumedBySensor_ = false; // per-tick nav/sensor arbitration flag

  layering::LayerIndex layers_;
  bool layersValid_ = false;
  // First-path cache for boundViewpointWorldPose().
  const X3DNode *vpWorldNode_ = nullptr;
  Mat4 vpWorld_ = Mat4::identity();
  std::uint64_t vpWorldTopology_ = 0;
  bool vpWorldValid_ = false;
  std::vector<const X3DNode *> vpWorldAncestors_;

  FieldListeners fieldListeners_;
  NodeIdentity identity_;
};

namespace execution_context_detail {
bool canCaptureUnits(const Scene &scene);
} // namespace execution_context_detail

} // namespace x3d::runtime

#endif
