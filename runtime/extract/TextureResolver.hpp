// TextureResolver.hpp —  texture-decode seam (consumer-supplied decoded pixels).
// namespace x3d::runtime::extract. Header-only, std-only, leaf.
//
// IO contract: the SDK never decodes image bytes. The consumer (or an embedder
// adapter around stb_image / libpng) supplies this callback; the SDK threads the
// result onto the RenderItem surface. Same Pending semantics as AssetResolver
// contract (A): Pending = not ready yet, retry next frame; never blocks a frame.
//
// PixelTexture (TextureRef::Source::Inline) is already decoded from SFImage::data
// and never goes through this resolver. This resolver handles Source::Url only.
//
// PIXEL format: RGBA8, tightly packed; stride = width * 4 bytes; origin =
// bottom-left (GL convention — matches MeshData::texcoords; no V-flip here).
//
// URL selection: the caller applies the MFString fallback order from TextureRef::url
// and passes the single authored URL to this resolver. URL selection (try-first,
// fall-through) is the caller's responsibility, exactly as in AssetResolver.
//
// default stub: makeNullTextureResolver() returns a callable that always returns
// makeFailed(). Legal to pass as a default; the PoC renders a white fallback.
// A null std::function is not legal to call; always use the stub.
//
#ifndef X3D_RUNTIME_EXTRACT_TEXTURE_RESOLVER_HPP
#define X3D_RUNTIME_EXTRACT_TEXTURE_RESOLVER_HPP

#include <cstdint>
#include <memory>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace x3d::runtime::extract {

// TexturePixels — decoded RGBA8 surface.
//
// rgba is tightly packed: stride = width * 4 bytes, origin = bottom-left
// (GL convention — matches MeshData::texcoords; no V-flip needed here).
// width and height are 0 on Pending and Failed results.
//
// layers is 1 for a 2D image. A cube-map image (§34.4.3 ImageCubeMapTexture,
// e.g. a DDS cube) decodes to layers = 6 equal faces stored one after another
// in X3D face order front, back, left, right, top, bottom, each bottom-left
// origin and upright as seen from the cube's centre (Figure 34.1).
//
// depth is 1 for a 2D image. A volume (§33.4.2 ImageTexture3D, a DDS volume or
// NRRD file) decodes to depth = number of slices stored one after another,
// slice 0 first, so texel (x, y, z) is at ((z * height + y) * width + x) * 4.
struct TexturePixels {
    std::uint32_t width  = 0;
    std::uint32_t height = 0;
    std::vector<std::uint8_t> rgba; // width * height * 4 * layers * depth bytes when Ready.
    std::uint32_t layers = 1;
    std::uint32_t depth = 1;
    // Colour channels in the source image (1 intensity, 2 intensity + alpha,
    // 3 RGB, 4 RGBA; ISO/IEC 19775-1 §18.2.1), as the decoder read them. The
    // rgba buffer is always RGBA8; 0 means the decoder did not say, and the SDK
    // infers the count from the pixels (TextureOutputs.hpp).
    std::uint32_t components = 0;
    // Whether every pixel's alpha is 255. makeReady() fills it in when it takes
    // ownership; unset on a surface shared some other way.
    std::optional<bool> opaque{};

    bool allOpaque() const {
        if (opaque) return *opaque;
        for (std::size_t i = 3; i < rgba.size(); i += 4)
            if (rgba[i] != 255) return false;
        return true;
    }
};

// TextureResolveStatus — lifecycle state of a texture resolve.
//
// Pending is only legal on the render-time path (same contract-A restriction as
// AssetResolver). A Pending texture never blocks a frame; the consumer renders
// the flat material colour meanwhile and retries on a later frame.
enum class TextureResolveStatus { Ready, Pending, Failed };

// TexturePixelResult — POD result carrier.
// TexturePixelsRef — shared, immutable handle to one decoded surface (ADR-0045).
//
// Decoded RGBA is the largest single payload the render feed carries (a 512x512
// surface is 1 MiB), and one URL is routinely referenced by many placements. The
// pixels are therefore co-owned rather than copied per placement: SceneExtractor
// memoizes each Ready resolve by URL, so N placements of one textured DEF'd Shape
// invoke the embedder's decoder once and share one buffer. Before this was a
// handle, 200 placements meant 200 resolver calls and 200 MiB retained.
//
// never null: a Pending/Failed result points at the shared empty surface, so
// `ref.resolvedPixels.pixels->rgba` is safe to dereference without a null check
// (guard on ready() for meaningfulness, as before).
using TexturePixelsRef = std::shared_ptr<const TexturePixels>;

inline const TexturePixelsRef &emptyTexturePixelsRef() {
    static const TexturePixelsRef kEmpty = std::make_shared<const TexturePixels>();
    return kEmpty;
}

struct TexturePixelResult {
    TextureResolveStatus status = TextureResolveStatus::Failed;
    TexturePixelsRef     pixels = emptyTexturePixelsRef();

    bool ready()   const { return status == TextureResolveStatus::Ready;   }
    bool pending() const { return status == TextureResolveStatus::Pending; }
    bool failed()  const { return status == TextureResolveStatus::Failed;  }

    // Own the supplied decoded pixels.
    static TexturePixelResult makeReady(TexturePixels p) {
        p.opaque.reset();
        p.opaque = p.allOpaque();
        return {TextureResolveStatus::Ready,
                std::make_shared<const TexturePixels>(std::move(p))};
    }
    // Zero-copy overload: re-publish an already-shared surface (the memo path, and
    // any backend holding its own decoded-texture cache).
    static TexturePixelResult makeReady(TexturePixelsRef p) {
        if (!p) return {TextureResolveStatus::Ready, emptyTexturePixelsRef()};
        return {TextureResolveStatus::Ready, std::move(p)};
    }
    static TexturePixelResult makePending() {
        return {TextureResolveStatus::Pending, emptyTexturePixelsRef()};
    }
    static TexturePixelResult makeFailed() {
        return {TextureResolveStatus::Failed, emptyTexturePixelsRef()};
    }
};

// TextureResolver — the callback type.
//
// (url) -> TexturePixelResult. `url` is the single authored URL — the caller
// has already applied the MFString fallback order from TextureRef::url.
// Copyable value type (std::function) — same threading contract as AssetResolver:
// owned by the consumer; the SDK never calls it during scene build.
using TextureResolver = std::function<TexturePixelResult(const std::string& url)>;

// Optional contextual callback. The URL stays authored; baseUrl is the source
// node's resolution directory (or the session/extractor fallback). The host
// owns URL joining, confinement and I/O. Takes precedence over TextureResolver.
using TextureResolverWithBase = std::function<TexturePixelResult(
    const std::string &url, const std::string &baseUrl)>;
// makeNullTextureResolver — default stub.
//
// Always returns makeFailed(). The PoC renders a white fallback for failed
// textures. Legal to use as the default when no real resolver is wired in.
struct NullTextureDecoder {
    TexturePixelResult operator()(const std::string&) const {
        return TexturePixelResult::makeFailed();
    }
};

inline TextureResolver makeNullTextureResolver() {
    return NullTextureDecoder{};
}

} // namespace x3d::runtime::extract

#endif // X3D_RUNTIME_EXTRACT_TEXTURE_RESOLVER_HPP
