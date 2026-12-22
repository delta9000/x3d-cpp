// The host's texture resolvers, their decoded surfaces and pending load reports.
#ifndef X3D_RUNTIME_EXTRACT_SCENE_TEXTURES_HPP
#define X3D_RUNTIME_EXTRACT_SCENE_TEXTURES_HPP

#include "RenderItem.hpp"
#include "TextureOutputs.hpp"
#include "TextureResolver.hpp"
#include "X3DExecutionContext.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime::extract {

/// References passed in must already carry their baseUrl.
class SceneTextures {
public:
  SceneTextures(TextureResolver resolver, TextureResolverWithBase resolverWithBase);

  /// Whether a resolver other than the null stub is set.
  bool canDecode() const;
  /// Tell the context's autoRefresh (§9.3.2) to wait for decode reports.
  void enableRefreshFeedback(const X3DExecutionContext &ctx) const;

  /// Fill in resolvedPixels, sharing decoded surfaces, and record the loads.
  void resolve(std::vector<TextureRef> &refs, const X3DExecutionContext &ctx);
  /// Queue each Ready ImageTexture or ImageTexture3D surface not yet handed out
  /// for its node, and report every decode state to autoRefresh.
  void recordLoads(const std::vector<TextureRef> &refs, const X3DExecutionContext &ctx);
  /// The surfaces queued since the last call.
  std::vector<TextureLoad> takeLoads();

  /// Decode one url of `ref` and keep the surface if it is usable. Requires
  /// canDecode().
  TextureResolveStatus probe(const TextureRef &ref, const std::string &url);

  /// Drop every decoded surface.
  void clearSurfaces();
  /// Drop refresh generations of nodes that left the scene.
  void prune(const std::unordered_set<const X3DNode *> &live);
  /// Drop what is kept for one node that left the scene.
  void forget(const X3DNode *node);

private:
  // Stamp refreshGeneration, and move the surface of a node refreshed since it
  // was memoized to stale_ so that its url is resolved again.
  void applyRefresh(std::vector<TextureRef> &refs, const X3DExecutionContext &ctx);

  TextureResolver resolver_;
  TextureResolverWithBase resolverWithBase_;
  // Ready results only, by URL (plus base for resolverWithBase_). A texture
  // still decoding is asked for again.
  std::unordered_map<std::string, TexturePixelResult> memo_;
  // Surfaces retired by autoRefresh, shown until the refreshed url is Ready.
  std::unordered_map<std::string, TexturePixelResult> stale_;
  // The refresh generation at which each node's surfaces were last retired.
  std::unordered_map<const X3DNode *, std::uint64_t> refreshSeen_;

  std::vector<TextureLoad> loads_;
  // The surface last queued per node. Weak owners tell a reused node or surface
  // address from the one reported.
  struct ReportedLoad {
    std::weak_ptr<X3DNode> node;
    std::weak_ptr<const TexturePixels> pixels;
  };
  std::unordered_map<const X3DNode *, ReportedLoad> reported_;
};

} // namespace x3d::runtime::extract

#endif
