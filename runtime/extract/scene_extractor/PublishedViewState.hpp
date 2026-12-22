// The camera, background and fog values last handed to the host.
#ifndef X3D_RUNTIME_EXTRACT_PUBLISHED_VIEW_STATE_HPP
#define X3D_RUNTIME_EXTRACT_PUBLISHED_VIEW_STATE_HPP

#include "RenderItem.hpp"

#include <cstdint>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace x3d::runtime::extract {

/// Compares each value with the one its reader saw before. Three readers have
/// their own baseline: delta(), background(), and the per-scope queries.
class PublishedViewState {
public:
  /// Flag `value` changed against the last one handed out for `scope` (a layer
  /// or a RenderedTexture), and remember it.
  CameraDesc handOut(const X3DNode *scope, CameraDesc value);
  BackgroundDesc handOut(const X3DNode *scope, BackgroundDesc value);
  FogDesc handOut(const X3DNode *scope, FogDesc value);
  /// Forget scopes that left the scene, so a node at a reused address reports
  /// changed. The null scope (the root layer) stays.
  void prune(const std::unordered_set<const X3DNode *> &live);

  /// Store the navigation layer's background. Its revision advances only when
  /// the value differs.
  void publishBackground(BackgroundDesc value);
  /// The published background with its revision, flagged against the last take.
  BackgroundDesc peekBackground() const;
  BackgroundDesc takeBackground();

  /// The navigation layer's values as of the last delta() or full snapshot.
  struct Baseline {
    std::optional<CameraDesc> camera;
    std::uint64_t backgroundRevision = 0;
    std::optional<FogDesc> fog;

    bool cameraDiffers(const CameraDesc &value) const {
      return !camera || !value.sameValue(*camera);
    }
    bool fogDiffers(const FogDesc &value) const { return !fog || !value.sameValue(*fog); }
  };
  const Baseline &baseline() const { return baseline_; }
  /// Move the baseline to `value`, and return whether it differed.
  bool advanceCamera(const CameraDesc &value);
  bool advanceBackground(BackgroundDesc value);
  bool advanceFog(const FogDesc &value);

private:
  template <class Desc>
  using Handed = std::unordered_map<const X3DNode *, std::optional<Desc>>;
  Handed<CameraDesc> cameras_;
  Handed<BackgroundDesc> backgrounds_; // not the navigation layer's
  Handed<FogDesc> fogs_;
  BackgroundDesc background_;
  std::uint64_t backgroundRevision_ = 0;
  std::uint64_t takenBackgroundRevision_ = 0;
  Baseline baseline_;
};

} // namespace x3d::runtime::extract

#endif
