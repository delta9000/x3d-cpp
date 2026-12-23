// Compiled HAnim skin bindings and the node edits that change them.
#ifndef X3D_RUNTIME_EXTRACT_SKIN_BINDINGS_HPP
#define X3D_RUNTIME_EXTRACT_SKIN_BINDINGS_HPP

#include "HAnimSkin.hpp"
#include "X3DExecutionContext.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace x3d::runtime::extract {

class SkinBindings {
public:
  /// The humanoid's binding, compiled on first use and after a binding edit.
  std::shared_ptr<const hanim::SkinBinding> binding(const X3DNode *humanoid,
                                                    const geo::GeoProjection &projection);
  std::uint64_t version(const X3DNode *humanoid) { return versions_[humanoid]; }

  /// Watch the nodes that pose `humanoid` or shape its binding.
  void watch(const X3DNode *humanoid);
  /// Forget the watched nodes. Bindings and versions stay.
  void clearWatches();
  /// Drop the binding of every humanoid that is not watched: takeChanges()
  /// cannot see its edits. Its next binding gets a new version.
  void dropUnwatched();

  /// Humanoids whose pose or binding changed in this tick, each moved to a
  /// new version. A second call in the same tick returns none.
  std::unordered_set<const X3DNode *> takeChanges(const X3DExecutionContext &ctx);

  /// Drop every binding and move its humanoid to a new version.
  void recompile();

  /// Drop bindings of humanoids that left the scene. Versions stay: a counter
  /// carried over to a reused address only moves forward, which still reads as
  /// a change.
  void prune(const std::unordered_set<const X3DNode *> &live);

private:
  using Owners = std::vector<const X3DNode *>; // humanoids
  struct Watch {
    Owners pose;
    Owners binding;
    std::optional<std::pair<SFVec3f, SFRotation>> bindFrame; // a joint's center, scaleOrientation
    std::optional<std::pair<MFInt32, MFVec3f>> displacer;       // coordIndex, displacements
  };
  std::unordered_map<const X3DNode *, Watch> watches_;
  std::unordered_map<const X3DNode *, std::shared_ptr<const hanim::SkinBinding>> bindings_;
  std::unordered_map<const X3DNode *, std::uint64_t> versions_;
  std::uint64_t syncedTick_ = UINT64_MAX;
};

} // namespace x3d::runtime::extract

#endif
