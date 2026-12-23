// ViewDependentSystem.hpp — viewer-dependent scene-graph evaluation.
// Run each tick() from the bound Viewpoint. Owns LOD level_changed tracking and
// ProximitySensor/VisibilitySensor enter/exit. Render-time selection (LOD child,
// Billboard rotation) lives in the per-path walk of SceneExtractor/PickSystem.
#ifndef X3D_RUNTIME_VIEW_DEPENDENT_SYSTEM_HPP
#define X3D_RUNTIME_VIEW_DEPENDENT_SYSTEM_HPP

#include "CoreTypes.hpp"
#include "Mat4.hpp"
#include "OrderedNodeMap.hpp"
#include "RenderItemRefs.hpp"
#include "X3DSystem.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d { struct WalkBudget; }

namespace x3d::runtime {

struct ViewVolume;

class ViewDependentSystem : public System {
public:
  void attach(X3DNode *node, X3DExecutionContext &ctx) override;

  // §22.4.1–§22.4.3: removing an active sensor ends its activity.
  void beforeDetach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &) override;

  // A capped path walk may leave some sensor instances unevaluated this tick.
  bool budgetExceeded() const;

  // Test/observer seam: invoked when an LOD's announced level changes.
  void setLevelChangedHook(std::function<void(X3DNode *, int)> h);

  // Test/observer seam: (sensor, isActive, eventTime) on each edge.
  void setSensorHook(std::function<void(X3DNode *, bool, double)> h);

  static constexpr std::size_t kMaxViewVolumes = 16;

  /// The frusta VisibilitySensor tests, at most kMaxViewVolumes. Set through
  /// X3DExecutionContext::setViews.
  void setViews(std::span<const ViewVolume> views);
  void update(double now, X3DExecutionContext &ctx) override;
  void endTick(double, X3DExecutionContext &ctx) override;

private:
  std::function<void(X3DNode *, int)> levelHook_;
  std::function<void(X3DNode *, bool, double)> sensorHook_;

  void announceLevel(X3DNode *node, int level, int &last, X3DExecutionContext &ctx);
  void advanceLevels(X3DExecutionContext &ctx, std::optional<std::size_t> view);
  // Nodes on a path from the scene roots to a target, unselected Switch and
  // LOD children included, so a selection change leaves it valid. A node
  // reference change does not.
  struct AncestorCache {
    std::unordered_set<const X3DNode *> nodes;
    const X3DExecutionContext *ctx = nullptr;
    std::uint64_t topology = 0, structure = 0;
    bool valid = false;

    void invalidate() { valid = false; }
  };
  template <class IsTarget>
  static void refresh(AncestorCache &cache, X3DExecutionContext &ctx, IsTarget &&isTarget);
  void deactivateIfActive(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx);
  void leaveHierarchy(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx);
  static const std::vector<std::shared_ptr<X3DNode>> &childrenOf(const X3DNode &n);
  void collectActive(X3DExecutionContext &ctx);
  void collectActiveFrom(const X3DNode *n, X3DExecutionContext &ctx,
                         Mat4 world, std::unordered_set<const X3DNode *> &seen,
                         WalkBudget &budget);
  static float segmentBoxFraction(const SFVec3f &p0w, const SFVec3f &p1w,
                                  const Mat4 &inv, const SFVec3f &center,
                                  const SFVec3f &size, bool entering);
  bool boxInFrustum(const Mat4 &w, const SFVec3f &center, const SFVec3f &size,
                    X3DExecutionContext &ctx, const X3DNode *layer) const;
  static bool vecEq(const SFVec3f &a, const SFVec3f &b);
  static bool rotEq(const SFRotation &a, const SFRotation &b);
  static bool unboundedSize(const SFVec3f &size);
  static bool insideBox(const SFVec3f &p, const SFVec3f &center, const SFVec3f &size);
  static SFRotation lookAtRotation(const SFVec3f &fwd, const SFVec3f &up);
  void updateProximity(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx);
  void updateVisibility(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx);
  void updateTransform(X3DNode *node, bool &last, double now, X3DExecutionContext &ctx);

  // Last emitted ProximitySensor pose and centerOfRotation.
  struct ProxState {
    bool has = false; SFVec3f pos{}; SFRotation ori{};
    bool corHas = false; SFVec3f cor{};
    extract::PathKey path;
  };

  // Previous tick's viewer world position + time, for interpolating the
  // boundary-crossing enter/exit time.
  struct MotionState { bool has = false; SFVec3f eyeWorld{}; double t = 0.0; };

  // Last emitted TransformSensor pose, for change-gating.
  struct TransformSensorState {
    bool has = false;
    SFVec3f pos{};
    SFRotation ori{};
    extract::PathKey path;
  };

  struct SensorPath {
    Mat4 world;
    // Pose sensors follow the occupied placement across motion and branch selection.
    extract::PathKey nodes;
  };

  struct SensorState {
    X3DNode *node;
    bool active;
  };

  using Frustum = std::array<std::array<double, 4>, 6>;
  std::array<Frustum, kMaxViewVolumes> frusta_{};
  std::size_t frustumCount_ = 0;
  struct LodState {
    int level = -1; // last announced level
    // The inverse of the last world frame the level was selected in.
    bool framed = false;
    Mat4 world, inverse;
  };
  OrderedNodeMap<X3DNode, LodState> lodLevel_;
  std::size_t forcedLodCount_ = 0;
  // Deliver simultaneous updates in attachment order so unrelated nodes
  // cannot change the trace by changing a sensor's allocation address.
  std::list<SensorState> sensors_;
  std::unordered_map<const X3DNode *, std::list<SensorState>::iterator> sensorIndex_;
  std::unordered_map<X3DNode *, ProxState> proxState_;
  std::unordered_map<X3DNode *, TransformSensorState> trSensorState_;
  std::unordered_map<X3DNode *, MotionState> motion_;
  std::unordered_map<const X3DNode *, std::vector<SensorPath>> sensorPaths_;
  AncestorCache sensorBelow_;
  AncestorCache forcedBelow_;
  // The collectActive walk's current path and how many §36 layout frames it is under.
  extract::PathKey walkPath_;
  int layoutDepth_ = 0;
  bool budgetExceeded_ = false;
};

} // namespace x3d::runtime
#endif
