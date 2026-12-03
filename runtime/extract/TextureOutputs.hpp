// TextureOutputs.hpp — the X3D 4.1 texture outputs sent once a texture loads.
//
// ISO/IEC 19775-1 v4.1 adds outputOnly fields that describe a loaded texture:
//   ImageTexture, MovieTexture   width, height, colorDepth   (SFInt32)
//   ImageTexture3D               width, height, depth, colorDepth
//   MovieTexture                 hasSound                     (SFBool)
// colorDepth is the number of colour channels (1 to 4, §18.2.1). "Once a source
// file is successfully loaded" the events are sent; nothing is sent before a
// load or after a failure, and an unchanged value is not re-sent.
//
// The SDK decodes no media itself. ImageTexture and ImageTexture3D loads it
// can see (the TextureResolver results the SceneExtractor threads onto
// TextureRefs; depth is TexturePixels::depth) are reported by RuntimeSession
// after each fullSnapshot()/delta(); a host that drives SceneExtractor
// directly calls reportTextureLoads() itself. Movie frames are decoded by the
// host, which calls
// reportTextureLoaded() / reportMovieHasSound() — the same pattern as
// reportMovieDuration (MediaTimeSystem.hpp). SoundSystem reports hasSound TRUE
// when it decodes a movie's audio track.
#ifndef X3D_RUNTIME_EXTRACT_TEXTURE_OUTPUTS_HPP
#define X3D_RUNTIME_EXTRACT_TEXTURE_OUTPUTS_HPP

#include "TextureResolver.hpp"
#include "X3DExecutionContext.hpp"
#include "x3d/nodes/ImageTexture.hpp"
#include "x3d/nodes/ImageTexture3D.hpp"
#include "x3d/nodes/MovieTexture.hpp"

#include <any>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

namespace x3d::runtime::extract {

/// Colour channels of a decoded surface: its `components` when the decoder
/// set it, else inferred from the RGBA8 pixels (grey when R = G = B
/// everywhere; alpha when any A is below 255). 0 for an empty surface.
inline int colorDepthOf(const TexturePixels &p) {
  if (p.components >= 1 && p.components <= 4) return static_cast<int>(p.components);
  if (p.rgba.size() < 4) return 0;
  bool grey = true, alpha = false;
  for (std::size_t i = 0; i + 3 < p.rgba.size(); i += 4) {
    grey = grey && p.rgba[i] == p.rgba[i + 1] && p.rgba[i] == p.rgba[i + 2];
    alpha = alpha || p.rgba[i + 3] != 255;
    if (!grey && alpha) break;
  }
  return (grey ? 1 : 3) + (alpha ? 1 : 0);
}

/// The size of one loaded texture. `depth` is used by ImageTexture3D only.
struct TextureLoadInfo {
  int width = 0;
  int height = 0;
  int colorDepth = 0;
  int depth = 0;
};

namespace detail_texture_outputs {
inline void send(X3DExecutionContext &ctx, x3d::nodes::X3DNode *node,
                 const char *field, int current, int value) {
  if (current != value) ctx.postOutputEvent(node, field, std::any(SFInt32{value}));
}
} // namespace detail_texture_outputs

/// Post the 4.1 load outputs of `texture` through the event cascade (delivered
/// on the next tick). Fields the node type lacks are skipped, and each output
/// is sent only when it differs from the node's current value. A no-op for
/// texture types without these fields.
inline void reportTextureLoaded(X3DExecutionContext &ctx, x3d::nodes::X3DNode &texture,
                                const TextureLoadInfo &info) {
  using detail_texture_outputs::send;
  if (auto *t = dynamic_cast<x3d::nodes::ImageTexture *>(&texture)) {
    send(ctx, t, "width", t->getWidth(), info.width);
    send(ctx, t, "height", t->getHeight(), info.height);
    send(ctx, t, "colorDepth", t->getColorDepth(), info.colorDepth);
  } else if (auto *m = dynamic_cast<x3d::nodes::MovieTexture *>(&texture)) {
    send(ctx, m, "width", m->getWidth(), info.width);
    send(ctx, m, "height", m->getHeight(), info.height);
    send(ctx, m, "colorDepth", m->getColorDepth(), info.colorDepth);
  } else if (auto *v = dynamic_cast<x3d::nodes::ImageTexture3D *>(&texture)) {
    send(ctx, v, "width", v->getWidth(), info.width);
    send(ctx, v, "height", v->getHeight(), info.height);
    send(ctx, v, "depth", v->getDepth(), info.depth);
    send(ctx, v, "colorDepth", v->getColorDepth(), info.colorDepth);
  }
}

/// MovieTexture.hasSound: whether the movie file has one or more audio tracks.
/// Sent only when it differs from the current value.
inline void reportMovieHasSound(X3DExecutionContext &ctx, x3d::nodes::MovieTexture &movie,
                                bool hasSound) {
  if (movie.getHasSound() != hasSound)
    ctx.postOutputEvent(&movie, "hasSound", std::any(SFBool{hasSound}));
}

/// One ImageTexture or ImageTexture3D surface the SceneExtractor resolved (see
/// SceneExtractor::takeTextureLoads).
struct TextureLoad {
  std::weak_ptr<x3d::nodes::X3DNode> node;
  TexturePixelsRef pixels;
};

/// Report each resolved surface whose node is still alive.
inline void reportTextureLoads(X3DExecutionContext &ctx,
                               const std::vector<TextureLoad> &loads) {
  for (const TextureLoad &load : loads) {
    auto node = load.node.lock();
    if (!node || !load.pixels || load.pixels->width == 0) continue;
    reportTextureLoaded(ctx, *node,
                        {static_cast<int>(load.pixels->width),
                         static_cast<int>(load.pixels->height),
                         colorDepthOf(*load.pixels),
                         static_cast<int>(load.pixels->depth)});
  }
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_TEXTURE_OUTPUTS_HPP
