// The indexed views a host draws, and the LOD level that each forced LOD has
// reached in the tracked viewer and in each of those views.
#ifndef X3D_RUNTIME_HOST_VIEWS_HPP
#define X3D_RUNTIME_HOST_VIEWS_HPP

#include "X3DExecutionContext.hpp"
#include "LODSelection.hpp"
#include "LayoutFrames.hpp"

#include <cstddef>
#include <optional>
#include <span>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {

class HostViews {
public:
  /// False, changing nothing, for a non-finite eye, a zero up vector or a size
  /// with one zero or negative side. A slot that keeps an eye keeps its levels.
  bool set(std::span<const ViewVolume> views);
  std::size_t size() const { return views_.size(); }

  /// Null for an absent view, or one without a usable eye or matrix.
  const ViewEye *eye(std::size_t index) const;
  const extract::HostProjection *projection(std::size_t index) const;
  /// eye(), with one warning when a second view is drawn and none were set.
  const ViewEye *drawEye(std::size_t index) const;
  /// `surface` as this view sees it, if it has an eye and a size.
  layout::Surface surface(std::size_t index, layout::Surface surface) const;

  /// The tracked viewer's levels, also for an absent view. Their address is fixed.
  const ForcedLodLevels &levels(std::optional<std::size_t> view = std::nullopt) const;
  void setLevels(ForcedLodLevels levels, std::optional<std::size_t> view);
  void clearLevels();
  void removeNodes(const std::unordered_set<const X3DNode *> &nodes);

private:
  struct View {
    std::optional<ViewEye> eye;
    Mat4 clip;
    ViewPixels pixels{};
    std::optional<extract::HostProjection> projection;
    ForcedLodLevels levels;
  };
  std::vector<View> views_;
  ForcedLodLevels trackedLevels_;
  mutable bool warnedMissing_ = false;
};

} // namespace x3d::runtime

#endif
