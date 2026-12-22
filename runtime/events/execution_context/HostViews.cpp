#include "HostViews.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <utility>

namespace x3d::runtime {

namespace {

bool finiteVector(const SFVec3f &v) {
  return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

std::optional<ViewEye> perspectiveEye(const Mat4 &inverse) {
  // At the projection centre clip x, y and w vanish. Unproject (0,0,1,0),
  // not the centre of the near plane. Parallel projections have no finite eye.
  const auto &m = inverse.m;
  if (m[11] == 0) return std::nullopt;
  const SFVec3f eye{m[8] / m[11], m[9] / m[11], m[10] / m[11]};
  // Remove any homogeneous point component from the clip +Y direction.
  const SFVec3f up{m[4] - m[7]*eye.x, m[5] - m[7]*eye.y, m[6] - m[7]*eye.z};
  if (!finiteVector(eye) || !finiteVector(up) || up == SFVec3f{}) return std::nullopt;
  return ViewEye{eye, up};
}

} // namespace

bool HostViews::set(std::span<const ViewVolume> views) {
  for (const auto &view : views) {
    const auto &[width, height] = view.pixels;
    if ((width || height) && (width <= 0 || height <= 0)) return false;
    if (view.eye && (!finiteVector(view.eye->position) || !finiteVector(view.eye->up) ||
                     view.eye->up == SFVec3f{}))
      return false;
  }
  // Keep the caller's indices even when a non-finite matrix is skipped by
  // visibility. A continuing slot retains its forceTransitions history.
  views_.resize(views.size());
  for (std::size_t i = 0; i < views_.size(); ++i) {
    auto &view = views_[i];
    const auto &from = views[i];
    view.clip = from.worldToClip;
    view.pixels = from.pixels;
    view.eye.reset();
    view.projection.reset();
    if (std::ranges::all_of(view.clip.m, [](float v) { return std::isfinite(v); })) {
      if (auto inverse = view.clip.tryInverse()) {
        view.projection =
            extract::HostProjection{*inverse, from.depth, view.pixels.width, view.pixels.height};
        view.eye = perspectiveEye(*inverse);
      }
      if (from.eye) view.eye = from.eye;
    }
    if (!view.eye) view.levels.clear();
  }
  return true;
}

const ViewEye *HostViews::eye(std::size_t index) const {
  return index < views_.size() && views_[index].eye ? &*views_[index].eye : nullptr;
}

const extract::HostProjection *HostViews::projection(std::size_t index) const {
  return index < views_.size() && views_[index].projection ? &*views_[index].projection : nullptr;
}

const ViewEye *HostViews::drawEye(std::size_t index) const {
  if (index > 0 && views_.empty() && !warnedMissing_) {
    warnedMissing_ = true;
    std::fputs("Multiple views without setViews: VisibilitySensor uses the symmetric Viewpoint frustum.\n", stderr);
  }
  return eye(index);
}

layout::Surface HostViews::surface(std::size_t index, layout::Surface surface) const {
  if (const auto *from = eye(index)) {
    const auto &view = views_[index];
    if (view.pixels.width) {
      surface.width = view.pixels.width;
      surface.height = view.pixels.height;
      surface.clip = view.clip;
      surface.eye = from->position;
    }
  }
  return surface;
}

const ForcedLodLevels &HostViews::levels(std::optional<std::size_t> view) const {
  return view && *view < views_.size() ? views_[*view].levels : trackedLevels_;
}

void HostViews::setLevels(ForcedLodLevels levels, std::optional<std::size_t> view) {
  if (!view) trackedLevels_ = std::move(levels);
  else if (*view < views_.size()) views_[*view].levels = std::move(levels);
}

void HostViews::clearLevels() {
  trackedLevels_.clear();
  for (auto &view : views_) view.levels.clear();
}

void HostViews::removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
  const auto detachedPath = [&](const auto &entry) {
    return std::any_of(entry.first.begin(), entry.first.end(),
                       [&](const X3DNode *node) { return nodes.contains(node); });
  };
  std::erase_if(trackedLevels_, detachedPath);
  for (auto &view : views_) std::erase_if(view.levels, detachedPath);
}

} // namespace x3d::runtime
