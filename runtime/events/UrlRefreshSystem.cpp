#include "UrlRefreshSystem.hpp"

#include "X3DExecutionContext.hpp"
#include "x3d/nodes/AudioClip.hpp"
#include "x3d/nodes/BufferAudioSource.hpp"
#include "x3d/nodes/FontLibrary.hpp"
#include "x3d/nodes/ImageCubeMapTexture.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"
#include "x3d/nodes/Inline.hpp"
#include "x3d/nodes/InlineGeometry.hpp"
#include "x3d/nodes/MovieTexture.hpp"
#include "x3d/nodes/PackagedShader.hpp"
#include "x3d/nodes/ShaderPart.hpp"
#include "x3d/nodes/ShaderProgram.hpp"
#include "x3d/nodes/X3DUrlObject.hpp"

namespace x3d::runtime {

namespace {
const x3d::nodes::X3DUrlObject *urlObject(const X3DNode *node) {
  return UrlRefreshSystem::refreshable(node)
             ? dynamic_cast<const x3d::nodes::X3DUrlObject *>(node)
             : nullptr;
}
bool decodedTexture(const X3DNode *node) {
  using namespace x3d::nodes;
  return dynamic_cast<const ImageTexture *>(node) ||
         dynamic_cast<const ImageTexture3D *>(node) ||
         dynamic_cast<const ImageCubeMapTexture *>(node);
}
} // namespace

bool UrlRefreshSystem::refreshable(const X3DNode *node) {
  using namespace x3d::nodes;
  // Anchor's url is a link, not content; Script refreshes in ScriptSystem;
  // DIS mappings supply an Inline URL, and hosts open GeoMetadata links on request.
  return dynamic_cast<const AudioClip *>(node) ||
         dynamic_cast<const BufferAudioSource *>(node) ||
         dynamic_cast<const FontLibrary *>(node) ||
         decodedTexture(node) ||
         dynamic_cast<const Inline *>(node) ||
         dynamic_cast<const InlineGeometry *>(node) ||
         dynamic_cast<const MovieTexture *>(node) ||
         dynamic_cast<const PackagedShader *>(node) ||
         dynamic_cast<const ShaderPart *>(node) ||
         dynamic_cast<const ShaderProgram *>(node);
}

void UrlRefreshSystem::attach(X3DNode *node, X3DExecutionContext &) {
  if (dynamic_cast<const x3d::nodes::X3DUrlObject *>(node) && refreshable(node))
    nodes_.try_emplace(node);
}

void UrlRefreshSystem::detach(X3DNode *node, X3DExecutionContext &) {
  nodes_.erase(node);
}

void UrlRefreshSystem::update(double now, X3DExecutionContext &ctx) {
  for (auto &[node, e] : nodes_) {
    const auto *url = urlObject(node);
    if (!url) continue;
    const bool load = url->getLoad() && !url->getUrl().empty();
    if (!load || url->getUrl() != e.url) {
      e.timer.close();
      e.selectedTextureUrl.clear();
      e.texturePending = false;
      e.tick = 0;
    }
    e.url = url->getUrl();
    if (!load) continue;
    const bool useFeedback = textureDecodeFeedback_ && decodedTexture(node);
    if (useFeedback && (e.texturePending || !e.timer.open)) continue;
    if (!e.timer.open) {
      e.timer.loaded(now, url->getAutoRefresh());
      continue;
    }
    if (!e.timer.due(now, url->getAutoRefresh(), url->getAutoRefreshTimeLimit())) continue;
    e.texturePending = useFeedback; // Wait for extraction to attempt this refresh.
    ++e.generation;
    e.tick = ctx.tickGeneration();
    ++revision_;
    ctx.markContentRefreshed(node);
  }
}

void UrlRefreshSystem::enableTextureDecodeFeedback() {
  if (textureDecodeFeedback_) return;
  textureDecodeFeedback_ = true;
  for (auto &[node, e] : nodes_)
    if (decodedTexture(node)) e.timer.close();
}

void UrlRefreshSystem::reportTextureDecode(const X3DNode *node,
                                           const std::string &selectedUrl,
                                           bool pending, double now) {
  if (!textureDecodeFeedback_ || !decodedTexture(node)) return;
  const auto it = nodes_.find(node);
  if (it == nodes_.end()) return;
  auto &e = it->second;
  const auto *url = urlObject(node);
  if (!url) return;
  if (!url->getLoad() || url->getUrl() != e.url) {
    e.timer.close();
    e.selectedTextureUrl.clear();
    e.texturePending = false;
    e.url = url->getUrl();
  }
  if (!url->getLoad() || e.url.empty()) return;

  if (pending) {
    e.texturePending = true;
    return;
  }
  if (selectedUrl.empty()) {
    e.timer.close();
    e.selectedTextureUrl.clear();
  } else {
    if (e.texturePending || !e.timer.open || e.selectedTextureUrl != selectedUrl)
      e.timer.loaded(now, url->getAutoRefresh());
    e.selectedTextureUrl = selectedUrl;
  }
  e.texturePending = false;
}

std::string UrlRefreshSystem::currentTextureUrl(const X3DNode *node) const {
  if (!textureDecodeFeedback_ || !node) return {};
  const auto it = nodes_.find(node);
  if (it == nodes_.end() || it->second.selectedTextureUrl.empty()) return {};
  const auto *url = urlObject(node);
  if (!url || !url->getLoad() || url->getUrl() != it->second.url) return {};
  return it->second.selectedTextureUrl;
}

std::uint64_t UrlRefreshSystem::generation(const X3DNode *node) const {
  const auto it = nodes_.find(node);
  return it == nodes_.end() ? 0 : it->second.generation;
}

std::uint64_t UrlRefreshSystem::refreshTick(const X3DNode *node) const {
  const auto it = nodes_.find(node);
  return it == nodes_.end() ? 0 : it->second.tick;
}

std::uint64_t refreshTickOf(const X3DExecutionContext &ctx, const X3DNode *node) {
  const auto *refresh = ctx.findSystem<UrlRefreshSystem>();
  return refresh ? refresh->refreshTick(node) : 0;
}

} // namespace x3d::runtime
