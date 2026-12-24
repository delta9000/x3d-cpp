// UrlRefreshSystem.hpp — §9.3.2 X3DUrlObject autoRefresh / autoRefreshTimeLimit.
//
// autoRefresh > 0 reloads a url node's content every that many seconds;
// autoRefreshTimeLimit bounds how long refreshing goes on, measured from the
// load that opened the refresh window (0 = no limit). load FALSE, an empty url
// or autoRefresh 0 refresh nothing. A url change or load going FALSE closes the
// window; the next load opens a new one. Both fields are read live each tick.
//
// UrlRefreshTimer is that policy for one node; ScriptSystem uses it for Script
// directly. UrlRefreshSystem runs it for every other url node whose content the
// SDK or its host loads: AudioClip, BufferAudioSource, FontLibrary,
// ImageCubeMapTexture, ImageTexture, ImageTexture3D, Inline, InlineGeometry,
// MovieTexture, PackagedShader, ShaderPart and ShaderProgram. It loads nothing
// itself: a due refresh bumps the node's generation() and marks the node
// DirtyField. The loaders act on that:
//   * InlineRuntimeSystem unloads and reloads the Inline / InlineGeometry.
//   * SoundSystem decodes AudioClip, BufferAudioSource url and MovieTexture
//     audio again and swaps the buffer in once it is Ready.
//   * SceneExtractor re-resolves the url textures (TextureRef::refreshGeneration),
//     re-selects the shaders of the Appearances using the node (their part urls
//     are fetched again), and stamps FontLibraryDesc::refreshGeneration so the
//     font backend fetches the file again.
// With SDK texture decoding enabled, the window opens on a successful decode
// and the clock waits for pending refreshes. Other loaders currently use URL
// field state to schedule refresh notifications.
#ifndef X3D_RUNTIME_URL_REFRESH_SYSTEM_HPP
#define X3D_RUNTIME_URL_REFRESH_SYSTEM_HPP

#include "OrderedNodeMap.hpp"
#include "CoreTypes.hpp"
#include "X3DSystem.hpp"

#include <cstdint>
#include <string>

namespace x3d::runtime {

/// The §9.3.2 refresh clock of one url node.
struct UrlRefreshTimer {
  double windowStart = 0.0; ///< scene time the window opened
  double nextAt = 0.0;      ///< scene time of the next refresh
  bool open = false;        ///< a load opened the window
  bool armed = false;       ///< nextAt is meaningful
  bool expired = false;     ///< autoRefreshTimeLimit has passed

  /// A url change or load FALSE: close the window. The next load opens one.
  void close() { *this = {}; }

  /// Content (re)loaded at `now`: open the window if closed and arm the
  /// next interval. A refresh leaves the window where it is.
  void loaded(double now, double interval) {
    if (!open) {
      open = true;
      windowStart = now;
    }
    arm(now, interval);
  }

  /// True when a refresh is due at `now` (and re-arms the next interval).
  /// An author change to either field takes effect on the next call.
  bool due(double now, double interval, double limit) {
    if (!open || expired || !(interval > 0.0)) {
      armed = false;
      return false;
    }
    if (!armed) {
      arm(now, interval);
      return false;
    }
    if (now < nextAt) return false;
    if (limit > 0.0 && now - windowStart > limit) {
      expired = true;
      armed = false;
      return false;
    }
    arm(now, interval);
    return true;
  }

private:
  void arm(double now, double interval) {
    armed = interval > 0.0;
    nextAt = now + interval;
  }
};

/**
 * @brief Runs UrlRefreshTimer for every non-Script url node (§9.3.2).
 * @details Installed by attachStandardRuntime (or attachUrlRefresh) ahead of
 *          the loaders, so a refresh is acted on in the tick it falls due.
 */
class UrlRefreshSystem : public System {
public:
  ~UrlRefreshSystem() override { retireCallbacksBeforeDestruction(); }

  void attach(X3DNode *node, X3DExecutionContext &ctx) override;
  void detach(X3DNode *node, X3DExecutionContext &ctx) override;
  void update(double now, X3DExecutionContext &ctx) override;

  /// Refreshes of `node` so far (0 = never, or not a url node). A loader that
  /// recorded the generation it loaded reloads when this moves.
  std::uint64_t generation(const X3DNode *node) const;
  /// The tick of the refresh `node` is loading for, for extract::RefreshScope.
  /// 0 before its first refresh and after a url change.
  std::uint64_t refreshTick(const X3DNode *node) const;
  /// Refreshes of all nodes so far; a cheap "anything refreshed?" check.
  std::uint64_t revision() const { return revision_; }

  /// The extraction resolver reports decode outcomes for image textures.
  void enableTextureDecodeFeedback();
  void reportTextureDecode(const X3DNode *node, const std::string &selectedUrl,
                           bool pending, double now);
  std::string currentTextureUrl(const X3DNode *node) const;

  /// True for the url node types this system refreshes.
  static bool refreshable(const X3DNode *node);

private:
  struct Entry {
    UrlRefreshTimer timer;
    MFString url;
    std::string selectedTextureUrl;
    bool texturePending = false;
    std::uint64_t generation = 0;
    std::uint64_t tick = 0; ///< X3DExecutionContext::tickGeneration() of the last refresh
  };
  OrderedNodeMap<const X3DNode, Entry> nodes_;
  std::uint64_t revision_ = 0;
  bool textureDecodeFeedback_ = false;
};

/// UrlRefreshSystem::refreshTick, 0 when `ctx` refreshes nothing.
std::uint64_t refreshTickOf(const X3DExecutionContext &ctx, const X3DNode *node);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_URL_REFRESH_SYSTEM_HPP
