#include "extract/scene_extractor/SceneTextures.hpp"
#include "Texture3D.hpp"
#include "TextureExtract.hpp"
#include "UrlRefreshSystem.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"

#include <iterator>
#include <utility>

namespace x3d::runtime::extract {

SceneTextures::SceneTextures(TextureResolver resolver, TextureResolverWithBase resolverWithBase)
  : resolver_(std::move(resolver)), resolverWithBase_(std::move(resolverWithBase)) {}

bool SceneTextures::canDecode() const {
  return resolverWithBase_ || (resolver_ && !resolver_.target<NullTextureDecoder>());
}

void SceneTextures::enableRefreshFeedback(const X3DExecutionContext &ctx) const {
  if (canDecode())
    if (auto *refresh = ctx.findSystem<UrlRefreshSystem>())
      refresh->enableTextureDecodeFeedback();
}

void SceneTextures::resolve(std::vector<TextureRef> &refs, const X3DExecutionContext &ctx) {
  enableRefreshFeedback(ctx);
  applyRefresh(refs, ctx);
  resolveTextureRefs(refs, resolver_, &memo_, resolverWithBase_, &stale_,
                     ctx.findSystem<UrlRefreshSystem>());
  recordLoads(refs, ctx);
}

void SceneTextures::applyRefresh(std::vector<TextureRef> &refs, const X3DExecutionContext &ctx) {
  const auto *refresh = ctx.findSystem<UrlRefreshSystem>();
  if (!refresh || refresh->revision() == 0) return;
  for (TextureRef &ref : refs) {
    applyRefresh(ref.multiStages, ctx);
    applyRefresh(ref.cubeFaces, ctx);
    applyRefresh(ref.tex3dSlices, ctx);
    const auto node = ref.sourceNode.lock();
    if (!node) continue;
    ref.refreshGeneration = refresh->generation(node.get());
    ref.refresh = refresh->refreshTick(node.get());
    if (ref.refreshGeneration == 0) {
      refreshSeen_.erase(node.get());
      continue;
    }
    auto &seen = refreshSeen_[node.get()];
    if (seen == ref.refreshGeneration) continue;
    seen = ref.refreshGeneration;
    for (const std::string &url : ref.url) {
      const auto key = textureMemoKey(url, ref, static_cast<bool>(resolverWithBase_));
      const auto hit = memo_.find(key);
      if (hit == memo_.end()) continue;
      stale_[key] = std::move(hit->second);
      memo_.erase(hit);
    }
  }
}

void SceneTextures::recordLoads(const std::vector<TextureRef> &refs,
                                const X3DExecutionContext &ctx) {
  for (const TextureRef &ref : refs) {
    recordLoads(ref.multiStages, ctx);
    recordLoads(ref.cubeFaces, ctx);
    recordLoads(ref.tex3dSlices, ctx);
    auto node = ref.sourceNode.lock();
    if (node)
      if (auto *refresh = ctx.findSystem<UrlRefreshSystem>())
        refresh->reportTextureDecode(node.get(), ref.resolvedUrl,
                                     ref.resolvedPixels.pending() || ref.refreshPending,
                                     ctx.now());
    if (!ref.resolvedPixels.ready() || !node ||
        (!dynamic_cast<const nodes::ImageTexture *>(node.get()) &&
         !dynamic_cast<const nodes::ImageTexture3D *>(node.get())))
      continue;
    ReportedLoad &last = reported_[node.get()];
    // An expired owner means the address now names a different node.
    if (!last.node.expired() && last.node.lock() == node &&
        last.pixels.lock() == ref.resolvedPixels.pixels)
      continue;
    last = {node, ref.resolvedPixels.pixels};
    loads_.push_back({node, ref.resolvedPixels.pixels});
  }
}

std::vector<TextureLoad> SceneTextures::takeLoads() {
  std::vector<TextureLoad> out;
  out.swap(loads_);
  return out;
}

TextureResolveStatus SceneTextures::probe(const TextureRef &ref, const std::string &url) {
  const bool withBase = static_cast<bool>(resolverWithBase_);
  const auto usable = [&](const TexturePixelResult &r) {
    return r.ready() && (ref.source != TextureRef::Source::Tex3D ||
                         (r.pixels && detail_texture3d::isDecodedVolume(*r.pixels)));
  };
  const auto key = textureMemoKey(url, ref, withBase);
  if (const auto hit = memo_.find(key); hit != memo_.end() && usable(hit->second))
    return TextureResolveStatus::Ready;
  const TexturePixelResult result = withBase ? resolverWithBase_(url, ref.baseUrl) : resolver_(url);
  if (usable(result)) {
    memo_.emplace(key, result);
    return TextureResolveStatus::Ready;
  }
  return result.pending() ? TextureResolveStatus::Pending : TextureResolveStatus::Failed;
}

void SceneTextures::clearSurfaces() {
  memo_.clear();
  stale_.clear();
}

void SceneTextures::prune(const std::unordered_set<const X3DNode *> &live) {
  for (auto it = refreshSeen_.begin(); it != refreshSeen_.end();)
    it = it->first && !live.count(it->first) ? refreshSeen_.erase(it) : std::next(it);
}

void SceneTextures::forget(const X3DNode *node) {
  refreshSeen_.erase(node);
  reported_.erase(node);
}

} // namespace x3d::runtime::extract
