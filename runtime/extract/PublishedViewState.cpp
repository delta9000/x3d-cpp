#include "extract/scene_extractor/PublishedViewState.hpp"

#include <iterator>
#include <utility>

namespace x3d::runtime::extract {

CameraDesc PublishedViewState::handOut(const X3DNode *scope, CameraDesc value) {
  auto &last = cameras_[scope];
  value.cameraChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

BackgroundDesc PublishedViewState::handOut(const X3DNode *scope, BackgroundDesc value) {
  auto &last = backgrounds_[scope];
  value.backgroundChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

FogDesc PublishedViewState::handOut(const X3DNode *scope, FogDesc value) {
  auto &last = fogs_[scope];
  value.fogChanged = !last || !value.sameValue(*last);
  last = value;
  return value;
}

void PublishedViewState::prune(const std::unordered_set<const X3DNode *> &live) {
  const auto prune = [&](auto &map) {
    for (auto it = map.begin(); it != map.end();)
      it = it->first && !live.count(it->first) ? map.erase(it) : std::next(it);
  };
  prune(cameras_);
  prune(fogs_);
  prune(backgrounds_);
}

void PublishedViewState::publishBackground(BackgroundDesc value) {
  if (backgroundRevision_ != 0 && value.sameValue(background_)) return;
  background_ = std::move(value);
  ++backgroundRevision_;
}

BackgroundDesc PublishedViewState::peekBackground() const {
  BackgroundDesc out = background_;
  out.revision = backgroundRevision_;
  out.backgroundChanged = backgroundRevision_ != takenBackgroundRevision_;
  return out;
}

BackgroundDesc PublishedViewState::takeBackground() {
  BackgroundDesc out = peekBackground();
  takenBackgroundRevision_ = out.revision;
  return out;
}

bool PublishedViewState::advanceCamera(const CameraDesc &value) {
  const bool changed = baseline_.cameraDiffers(value);
  baseline_.camera = value;
  return changed;
}

bool PublishedViewState::advanceBackground(BackgroundDesc value) {
  publishBackground(std::move(value));
  const bool changed = backgroundRevision_ != baseline_.backgroundRevision;
  baseline_.backgroundRevision = backgroundRevision_;
  return changed;
}

bool PublishedViewState::advanceFog(const FogDesc &value) {
  const bool changed = baseline_.fogDiffers(value);
  baseline_.fog = value;
  return changed;
}

} // namespace x3d::runtime::extract
