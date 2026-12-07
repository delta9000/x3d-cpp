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
} // namespace

bool UrlRefreshSystem::refreshable(const X3DNode *node) {
  using namespace x3d::nodes;
  // Anchor's url is a link, not content; Script refreshes in ScriptSystem;
  // DISEntityTypeMapping and GeoMetadata reference documents nothing loads.
  return dynamic_cast<const AudioClip *>(node) ||
         dynamic_cast<const BufferAudioSource *>(node) ||
         dynamic_cast<const FontLibrary *>(node) ||
         dynamic_cast<const ImageCubeMapTexture *>(node) ||
         dynamic_cast<const ImageTexture *>(node) ||
         dynamic_cast<const ImageTexture3D *>(node) ||
         dynamic_cast<const Inline *>(node) ||
         dynamic_cast<const InlineGeometry *>(node) ||
         dynamic_cast<const MovieTexture *>(node) ||
         dynamic_cast<const PackagedShader *>(node) ||
         dynamic_cast<const ShaderPart *>(node) ||
         dynamic_cast<const ShaderProgram *>(node);
}

void UrlRefreshSystem::attach(X3DNode *node, X3DExecutionContext &) {
  if (urlObject(node)) nodes_.try_emplace(node);
}

void UrlRefreshSystem::detach(X3DNode *node, X3DExecutionContext &) {
  nodes_.erase(node);
}

void UrlRefreshSystem::update(double now, X3DExecutionContext &ctx) {
  for (auto &[node, e] : nodes_) {
    const auto *url = urlObject(node);
    if (!url) continue;
    const bool load = url->getLoad() && !url->getUrl().empty();
    if (!load || url->getUrl() != e.url) e.timer.close();
    e.url = url->getUrl();
    if (!load) continue;
    if (!e.timer.open) {
      e.timer.loaded(now, url->getAutoRefresh());
      continue;
    }
    if (!e.timer.due(now, url->getAutoRefresh(), url->getAutoRefreshTimeLimit())) continue;
    ++e.generation;
    ++revision_;
    ctx.markContentRefreshed(node);
  }
}

std::uint64_t UrlRefreshSystem::generation(const X3DNode *node) const {
  const auto it = nodes_.find(node);
  return it == nodes_.end() ? 0 : it->second.generation;
}

} // namespace x3d::runtime
