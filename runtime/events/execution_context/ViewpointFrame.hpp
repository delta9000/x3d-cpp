// The first-path parent frame of the bound viewpoint. Camera queries come many
// times per tick, and worldOf() walks the scene, so the result is held until a
// transform above the viewpoint is written, the binding changes, or the topology does.
#ifndef X3D_RUNTIME_VIEWPOINT_FRAME_HPP
#define X3D_RUNTIME_VIEWPOINT_FRAME_HPP

#include "PickSystem.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace x3d::runtime {

class ViewpointFrame {
public:
  const Mat4 &world(const X3DNode *viewpoint, std::uint64_t topology, const PickSystem &pick) {
    if (!valid_ || viewpoint_ != viewpoint || topology_ != topology) {
      world_ = pick.worldOf(viewpoint, &ancestors_);
      viewpoint_ = viewpoint;
      topology_ = topology;
      valid_ = true;
    }
    return world_;
  }
  bool valid() const { return valid_; }
  void invalidate() { valid_ = false; }
  /// The local matrix of `node` changed.
  void transformWritten(const X3DNode *node) {
    if (valid_ && std::find(ancestors_.begin(), ancestors_.end(), node) != ancestors_.end()) valid_ = false;
  }

private:
  const X3DNode *viewpoint_ = nullptr;
  Mat4 world_ = Mat4::identity();
  std::uint64_t topology_ = 0;
  bool valid_ = false;
  std::vector<const X3DNode *> ancestors_;
};

} // namespace x3d::runtime

#endif
