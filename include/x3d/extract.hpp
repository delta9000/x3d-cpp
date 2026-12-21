// Drive a context and read the render feed with x3d_cpp::sdk.
#ifndef X3D_SDK_EXTRACT_HPP
#define X3D_SDK_EXTRACT_HPP

#include "x3d/document.hpp"

#include "Aabb.hpp"
#include "AssetResolver.hpp"
#include "CameraFit.hpp"
#include "Visibility.hpp"
#include "DirtyTracker.hpp"
#include "FontMetrics.hpp"
#include "GltfWriter.hpp"
#include "Mat4.hpp"
#include "MeshBuilder.hpp"
#include "PickSystem.hpp"
#include "Ray.hpp"
#include "RenderItem.hpp"
#include "SceneExtractor.hpp"
#include "SplatProjection.hpp"
#include "TextureOutputs.hpp"
#include "TextureResolver.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DSystem.hpp"

#include <any>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace x3d::sdk {

// ── Node inspection ─────────────────────────────────────────────── [EXPERIMENTAL]
/// Visit each reachable node once, before its children, in reflected field
/// order. Includes inactive branches, loaded Inline children, and PROTO peers;
/// does not fetch resources or visit uninstantiated PROTO declarations.
/// `visit` receives a borrowed X3DNode*. Do not mutate the graph during a walk.
template <class F> inline void forEachNode(const Scene &scene, F &&visit) {
  x3d::runtime::detail::forEachNode(scene, std::forward<F>(visit));
}

/// Copy a generated reflected field by its exact X3D name and C++ value type.
/// Missing/unreadable fields and type mismatches return nullopt; no conversion
/// or event-name aliasing is performed. Author-declared Script fields require
/// the context-aware Script/SAI APIs. Getter/copy exceptions propagate.
template <class T>
std::optional<T> readField(const X3DNode &node, const char *name) {
  for (const auto &field : node.fields()) {
    if (field.x3dName != name) continue;
    if (!field.get) return std::nullopt;
    const std::any value = field.get(node);
    if (const T *typed = std::any_cast<T>(&value)) return *typed;
    return std::nullopt;
  }
  return std::nullopt;
}

// Execution context (runtime / tick)
// Construct one per loaded document, default-constructed. Setup order:
//   ctx.buildSceneGraph(doc.scene);   // index transforms/bindings/pick tree
//   ctx.buildFrom(doc.scene);         // resolve DEF-named ROUTEs + IS redirects
//   x3d::runtime::attachStandardRuntime(doc.scene, ctx); // built-in behaviors
//   ctx.addSystem(...) / ctx.addScriptSystem(...);  // optional; before first tick()
// Then once per frame: set inputs, ctx.tick(now) [now = seconds since start],
// read the pull surface.
using x3d::runtime::X3DExecutionContext;
using x3d::runtime::FieldWriteResult; ///< ctx.writeField's [[nodiscard]] outcome
using x3d::runtime::fieldWriteResultName;
using x3d::runtime::BridgeResult;
using x3d::runtime::RouteError;
using x3d::runtime::System;
using x3d::runtime::DirtyTracker; ///< per-tick change set
using x3d::runtime::PickResult;
using x3d::runtime::Ray;
using x3d::runtime::Mat4; ///< column-major 4×4
using x3d::runtime::ClipDepth;
using x3d::runtime::ViewPixels;
using x3d::runtime::ViewVolume; ///< One view for RuntimeSession::setViews
using x3d::runtime::ViewEye; ///< Position and up for RuntimeSession::setViewVolumes
using x3d::runtime::Aabb;

// Extraction / render feed
// In-process descriptors, not a wire/ABI contract. See docs/wiki/reference/native-host-contract.md.
using x3d::runtime::extract::SceneExtractor;
using x3d::runtime::extract::RenderItem;
using x3d::runtime::extract::RenderDelta;
using x3d::runtime::extract::RenderItemId;
using x3d::runtime::extract::kInvalidRenderItemId;
using x3d::runtime::extract::PathKey;
using x3d::runtime::extract::PathKeyHash;
using x3d::runtime::extract::PathKeyEqual;
using x3d::runtime::extract::GeomId; ///< in-process, baseline-scoped content key
using x3d::runtime::extract::GeomIdHash;
using x3d::runtime::extract::MeshData;
using x3d::runtime::extract::writeGlb; ///< render items -> binary glTF 2.0
using x3d::runtime::extract::GltfWriteOptions;
using x3d::runtime::extract::GltfWriteReport;
using x3d::runtime::extract::GltfSceneExtras; ///< lights, cameras, environment, animations
using x3d::runtime::extract::gltfExtrasFrom;
using x3d::runtime::extract::Topology;
using x3d::runtime::extract::MaterialDesc;
using x3d::runtime::extract::MaterialModel;
using x3d::runtime::extract::AlphaMode;
using x3d::runtime::extract::LightDesc;
using x3d::runtime::extract::CameraDesc;
using x3d::runtime::ViewpointDesc;            ///< X3DExecutionContext::viewpoints()
using x3d::runtime::extract::verticalFov;     ///< X3D min-dimension FOV as a vertical angle
using x3d::runtime::extract::Frustum;
using x3d::runtime::extract::offAxisView;
using x3d::runtime::extract::offAxisProjection;
using x3d::runtime::extract::reverseOffAxisProjection;
using x3d::runtime::extract::reverseProjection;
using x3d::runtime::extract::projection;      ///< GL projection matrix for a CameraDesc
using x3d::runtime::extract::lookAt;          ///< world->camera matrix from eye and target
using x3d::runtime::extract::fitClipPlanes;   ///< near/far that cover a bounding box
using x3d::runtime::extract::fitCamera;       ///< view-all camera for a bounding box
using x3d::runtime::extract::BackgroundDesc;
using x3d::runtime::extract::FogDesc; ///< bound Fog (§24.4.2)
using x3d::runtime::extract::RenderedTextureDesc; ///< X3D 4.1 RenderedTexture scene
using x3d::runtime::extract::GeoMetadataDesc;    ///< Geospatial summary, targets and metadata links
using x3d::runtime::extract::FontLibraryDesc;     ///< X3D 4.1 FontLibrary for the font backend
using x3d::runtime::extract::SplatData;           ///< X3D 4.1 GaussianSplats (MeshData::splats)
using x3d::runtime::extract::ProjectedSplat;      ///< a splat in screen space
using x3d::runtime::extract::projectSplats;       ///< sorted screen-space splats for a camera

// Seams (embedder-supplied IO)

// Tessellation density and font-metrics build knobs.
using x3d::runtime::extract::MeshBuildOptions;

// Asset resolution (ADR-0023):
//   render-time may return Pending (retry next frame). A Pending Inline loads
//   on a later session tick; a Pending top-level EXTERNPROTO makes the load
//   report LoadResult::Status::Pending (ADR-0101).
// [EXPERIMENTAL] Optional render-time source-base context (ADR-0063).
using x3d::runtime::extract::AssetResolverWithBase;
using x3d::runtime::extract::AssetResolver;
using x3d::runtime::extract::ResourceDiagnostic;
using x3d::runtime::extract::ResourceRequest;
using x3d::runtime::extract::AssetResult;
using x3d::runtime::extract::AssetStatus;
using x3d::runtime::extract::AssetKind;

// Embedder returns decoded RGBA pixels, retained on TextureRef (ADR-0024).
// [EXPERIMENTAL] TextureResolverWithBase adds source-base context (ADR-0063).
using x3d::runtime::extract::TextureResolverWithBase;
using x3d::runtime::extract::TextureResolver;
using x3d::runtime::extract::TexturePixelResult;
using x3d::runtime::extract::TexturePixels;
using x3d::runtime::extract::TextureResolveStatus;
using x3d::runtime::extract::TextureRef;
using x3d::runtime::extract::SamplerParams;
// X3D 4.1 texture load outputs (width/height/colorDepth, depth, hasSound).
using x3d::runtime::extract::TextureLoadInfo;
using x3d::runtime::extract::TextureLoad;
using x3d::runtime::extract::colorDepthOf;
using x3d::runtime::extract::reportTextureLoaded;
using x3d::runtime::extract::reportTextureLoads;
using x3d::runtime::extract::reportMovieHasSound;

// Embedder supplies glyph metrics; the SDK performs Text layout (ADR-0025).
// The default is a monospaced stub.
using x3d::runtime::extract::FontMetrics;
using x3d::runtime::extract::FontShaper;
using x3d::runtime::extract::ShapedGlyph;
using x3d::runtime::extract::ShapedTextLine;
using x3d::runtime::extract::TextShapingRequest;
using x3d::runtime::extract::FontKey;
using x3d::runtime::extract::GlyphAtlasId;
using x3d::runtime::extract::GlyphMetrics;
using x3d::runtime::extract::GlyphResult;
using x3d::runtime::extract::GlyphStatus;
using x3d::runtime::extract::makeMonospaceStub; ///< default glyph advance is 0.6 em

struct TextGlyphRequest {
  const X3DNode *node = nullptr;         ///< Borrowed Text node identity.
  std::vector<std::string> families;     ///< FontStyle.family fallback list.
  std::string style;                     ///< Effective FontStyle.style.
  std::string resolvedFamily;            ///< Family used in FontKey.
  std::string language{};                ///< FontStyle.language, as FontKey::language.
  std::vector<std::uint32_t> codepoints; ///< Unique, in first appearance order.
};

/// Read the current glyph request for one Text node. Returns nullopt for other
/// node types. Pass the extraction FontMetrics for the same family support
/// probes. With no backend, selection matches the default monospace stub.
std::optional<TextGlyphRequest>
textGlyphRequest(const X3DNode &node, const FontMetrics &fontMetrics = {});

/// Collect one request per reachable Text in forEachNode order, including
/// inactive branches. Keep the scene stable while collecting requests.
std::vector<TextGlyphRequest>
textGlyphRequests(const Scene &scene, const FontMetrics &fontMetrics = {});

} // namespace x3d::sdk

#endif // X3D_SDK_EXTRACT_HPP
