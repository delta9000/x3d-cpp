#include "extract/scene_extractor/BaseUrls.hpp"

#include <utility>

namespace x3d::runtime::extract {

BaseUrls::BaseUrls(std::string configured) : configured_(std::move(configured)) {}

const std::string &BaseUrls::of(const X3DNode *node, const Scene &scene,
                                std::uint64_t topologyRevision) {
  if (last_.node != node || last_.revision != topologyRevision) {
    last_ = {node, topologyRevision, configured_};
    for (const auto &[weak, base] : scene.nodeBaseUrls)
      if (weak.lock().get() == node) { last_.base = base; break; }
  }
  return last_.base;
}

void BaseUrls::assign(TextureRef &ref, const Scene &scene) const {
  const auto origin = scene.nodeBaseUrls.find(ref.sourceNode);
  ref.baseUrl = origin == scene.nodeBaseUrls.end() ? configured_ : origin->second;
  for (auto &stage : ref.multiStages) assign(stage, scene);
  for (auto &face : ref.cubeFaces) assign(face, scene);
  for (auto &slice : ref.tex3dSlices) assign(slice, scene);
}

} // namespace x3d::runtime::extract
