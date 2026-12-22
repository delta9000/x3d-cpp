// What the last viewpoint change did, for the systems that place the viewer and
// those that sense its motion. Ticks are X3DExecutionContext::tickGeneration().
#ifndef X3D_RUNTIME_VIEWPOINT_MARKS_HPP
#define X3D_RUNTIME_VIEWPOINT_MARKS_HPP

#include "BindingStack.hpp"

#include <cstdint>
#include <optional>
#include <utility>

namespace x3d::runtime {

class ViewpointMarks {
public:
  /// The last binding change that ViewpointBindSystem has not applied yet.
  BindTransition pendingBind() const { return pendingBind_; }
  void setPendingBind(BindTransition transition) { pendingBind_ = transition; }

  /// The active layer's viewer jumped to another place in this tick.
  void markJump(std::uint64_t tick) { jumpTick_ = tick; }
  bool jumped(std::uint64_t tick) const { return jumpTick_ == tick; }

  /// The viewer arrived where a bind or a finished transition put it.
  void markLanding() { ++landings_; }
  std::uint64_t landings() const { return landings_; }

  /// viewAll framed the scene for this layer's viewer in this tick.
  void markFramed(const X3DNode *layer, std::uint64_t tick) { framed_ = {layer, tick}; }
  bool framed(const X3DNode *layer, std::uint64_t tick) const {
    return framed_ && framed_->first == layer && framed_->second == tick;
  }

private:
  BindTransition pendingBind_ = BindTransition::None;
  std::optional<std::uint64_t> jumpTick_;
  std::uint64_t landings_ = 0;
  std::optional<std::pair<const X3DNode *, std::uint64_t>> framed_;
};

} // namespace x3d::runtime

#endif
