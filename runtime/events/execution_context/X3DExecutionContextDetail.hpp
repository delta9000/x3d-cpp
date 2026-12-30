#ifndef X3D_RUNTIME_EXECUTION_CONTEXT_DETAIL_HPP
#define X3D_RUNTIME_EXECUTION_CONTEXT_DETAIL_HPP

#include "BrowserState.hpp"
#include "FieldListeners.hpp"
#include "HostViews.hpp"
#include "ParentIndex.hpp"
#include "ProtoInterfaces.hpp"
#include "ViewpointFrame.hpp"
#include "ViewpointPaths.hpp"
#include "X3DExecutionContext.hpp"
#include "BindingSystem.hpp"
#include "BoundsSystem.hpp"
#include "FontScopes.hpp"
#include "Layering.hpp"
#include "LayoutFrames.hpp"
#include "PickSystem.hpp"
#include "TransformSystem.hpp"

#include <algorithm>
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
  bool committing_ = false; // a SceneStage marks its writes and then edits the scene once
  const std::unordered_set<const X3DNode *> *arriving_ = nullptr; // walked, but not in the scene yet
  bool rootsUnread_ = false; // the root list was indexed before its nodes had joined
  bool rootsDistinct_ = false; // sceneRoots_ is known to name each node once
  ParentIndex parents_;
  NodeRefs parkedRoutes_;  // removed nodes whose ROUTEs stay until they die
  NodeRefs retired_;       // removed nodes that lost their ROUTEs, noted in cascade_.removed_ until they die
  // What takeDetachedInstances() returns next.
  std::unordered_map<X3DNode *, std::weak_ptr<X3DNode>> detachedInstances_;
  std::size_t parkedPurgeAt_ = 0; // parkedRoutes_ size that triggers the next scan
  std::size_t retiredPurgeAt_ = 0; // retired_ size that triggers the next scan
  std::size_t loosePurgeAt_ = 0;  // cascade_.loose_ size that triggers the next scan
  std::unordered_set<const X3DNode *> pendingDetach_;
  int detachRounds_ = 0; // of flushDetachedNodes() in this tick

  FontScopes fontScopes_; // as of fontScopesTopology_
  std::optional<std::uint64_t> fontScopesTopology_;

  TransformSystem transforms_;
  BoundsSystem bounds_;
  BindingSystem bindings_;
  HostViews hostViews_;
  PickSystem pick_;
  PointerState pointer_;      // latest state, written by the host
  PointerState pointerTick_;  // the state this tick's systems see
  std::optional<PointerState> pointerBorrowed_; // borrowPointer()
  bool pointerReturning_ = false; // the next tick is the last to see it
  void returnPointer() {
    pointerReturning_ = false;
    if (!pointerBorrowed_) return;
    // Systems notice a change by these counters.
    pointer_.revision = std::max(pointer_.revision, pointerBorrowed_->revision) + 1;
    pointer_.motion = std::max(pointer_.motion, pointerBorrowed_->motion) + 1;
    pointer_.edges.clear();
    pointerBorrowed_.reset();
  }
  KeyState keys_;
  std::optional<Mat4> viewerWorldPose_; // host-owned absolute camera override
  HeadPose head_;
  layout::Surface surface_; // §36 drawing surface
  // Private default cameras are created on demand by navigation. They have
  // no scene identity and never occupy a binding stack.
  std::unordered_map<const X3DNode *, std::unique_ptr<X3DNode>> defaultViewpoints_;
  std::unordered_map<const X3DNode *, ViewpointOffset> offsets_; // per-viewpoint user offset
  ViewpointMarks viewpointMarks_;
  // The last posted viewpoint selection per layer, until the cascade has bound it.
  struct Step {
    NodeId to;
    const X3DNode *bound;
    std::uint64_t tick;
  };
  std::unordered_map<const X3DNode *, Step> steps_;
  BrowserState browser_;
  bool pointerConsumedBySensor_ = false; // per-tick nav/sensor arbitration flag

  layering::LayerIndex layers_;
  bool layersValid_ = false;
  ViewpointFrame viewpointFrame_;
  ViewpointPaths viewpointPaths_;

  FieldListeners fieldListeners_;
  NodeIdentity identity_;
};

namespace execution_context_detail {
bool canCaptureUnits(const Scene &scene);
} // namespace execution_context_detail

} // namespace x3d::runtime

#endif
