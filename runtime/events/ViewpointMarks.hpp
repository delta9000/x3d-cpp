// What the last viewpoint change did, for the systems that place the viewer and
// those that sense its motion. Ticks are X3DExecutionContext::tickGeneration().
#ifndef X3D_RUNTIME_VIEWPOINT_MARKS_HPP
#define X3D_RUNTIME_VIEWPOINT_MARKS_HPP

#include "BindingStack.hpp"

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <utility>

namespace x3d::runtime {

class ViewpointMarks {
public:
  /// The last binding change in a layer's Viewpoint stack that
  /// ViewpointBindSystem has not applied yet.
  void setPendingBind(const X3DNode *layer, BindTransition transition) { pendingBinds_[layer] = transition; }
  /// Consume every pending change.
  std::unordered_map<const X3DNode *, BindTransition> takePendingBinds() {
    return std::exchange(pendingBinds_, {});
  }

  /// This layer's viewer jumped to another place in this tick.
  void markJump(const X3DNode *layer, std::uint64_t tick) { jumpTicks_[layer] = tick; }
  bool jumped(const X3DNode *layer, std::uint64_t tick) const {
    const auto jump = jumpTicks_.find(layer);
    return jump != jumpTicks_.end() && jump->second == tick;
  }

  /// The active layer's viewer arrived where a bind or a finished transition put it.
  void markLanding() { ++landings_; }
  std::uint64_t landings() const { return landings_; }

  /// viewAll framed the scene for this layer's viewer in this tick.
  void markFramed(const X3DNode *layer, std::uint64_t tick) { framed_ = {layer, tick}; }
  bool framed(const X3DNode *layer, std::uint64_t tick) const {
    return framed_ && framed_->first == layer && framed_->second == tick;
  }

private:
  std::unordered_map<const X3DNode *, BindTransition> pendingBinds_;
  std::unordered_map<const X3DNode *, std::uint64_t> jumpTicks_;
  std::uint64_t landings_ = 0;
  std::optional<std::pair<const X3DNode *, std::uint64_t>> framed_;
};

} // namespace x3d::runtime

#endif
