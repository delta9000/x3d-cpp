// Include this header and link x3d_cpp::sdk for the headless SDK surface.
// Simulation and extraction perform no resource I/O; embedders supply callbacks.
// Optional source-tree backends provide file/HTTP/FTP, stb fonts, and pl_mpeg;
// the AudioBackend seam has a dependency-free BuiltinDspBackend implementation.
// parseFile() and the default Inline/EXTERNPROTO resolvers can read local files.
// Inject both parse resolvers for a fully host-controlled resource boundary.
// See docs/wiki/reference/seam-matrix.md for interface stability.
//
// Canonical usage:
//   #include "x3d/sdk.hpp"
//   namespace sdk = x3d::sdk;
//   sdk::X3DDocument doc = sdk::parseFile("scene.x3dv");
//   sdk::X3DExecutionContext ctx;
//   ctx.buildSceneGraph(doc.scene);
//   ctx.buildFrom(doc.scene);
//   x3d::runtime::attachStandardRuntime(doc.scene, ctx);
//   sdk::SceneExtractor ex(ctx, doc.scene);
//   sdk::RenderDelta f0 = ex.fullSnapshot();          // upload f0.added
//   // each frame, with `now` = seconds since start (any monotonic clock):
//   while (running) { ctx.tick(now); auto d = ex.delta(); /* apply d */ }
#ifndef X3D_SDK_HPP
#define X3D_SDK_HPP

#include <any>
#include <cstdint>
#include <optional>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

// Implementation headers (all reachable bare-name via the x3d_cpp include path).
#include "X3DParse.hpp"
#include "X3DCodecs.hpp"
#include "SceneBuilder.hpp"
#include "X3DVersionFit.hpp"
#include "X3DRuntime.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DSystem.hpp"
#include "DirtyTracker.hpp"
#include "PickSystem.hpp"
#include "Ray.hpp"
#include "Mat4.hpp"
#include "Aabb.hpp"
#include "RuntimeSession.hpp"
#include "SceneExtractor.hpp"
#include "RenderItem.hpp"
#include "CameraFit.hpp"
#include "MeshBuilder.hpp"
#include "GltfWriter.hpp"
#include "HAnimNames.hpp"
#include "HAnimIK.hpp"
#include "HAnimMass.hpp"
#include "Validate.hpp"
#include "SplatProjection.hpp"
#include "AssetImport.hpp"
#include "ImportInlineResolver.hpp"
#include "AssetResolver.hpp"
#include "TextureResolver.hpp"
#include "TextureOutputs.hpp"
#include "FontMetrics.hpp"
#include "GeometryBounds.hpp"
#include "ScriptEngine.hpp"
#include "ScriptSystem.hpp"
#include "SaiContext.hpp"
#include "x3d/nodes/Text.hpp"

namespace x3d::sdk {

// Loading
using x3d::codec::parseFile;
using x3d::codec::parseDocument;
using x3d::codec::LoadResult;      ///< non-throwing load outcome
using x3d::codec::loadFile;        ///< parseFile without exceptions
using x3d::codec::loadDocument;    ///< parseDocument without exceptions
using x3d::codec::loadStatusName;
using x3d::codec::FileReadError;
using x3d::codec::ParseLimits;     ///< input, depth, node, PROTO, Inline and field budgets
using x3d::ParseResourceLimitError; ///< a ParseLimits limit was exceeded
using x3d::Budget;                  ///< caller-owned deadline and cancel flag (ADR-0099)
using x3d::OperationCancelled;      ///< a Budget stopped the operation
using x3d::codec::Encoding;
using x3d::codec::localFileProtoResolver; ///< default file-local EXTERNPROTO resolver (cycle-safe)
using x3d::codec::ProtoDeclarationResolver;

using x3d::runtime::X3DDocument;
using x3d::runtime::Scene;
using x3d::runtime::Profile;
using x3d::runtime::Head;
using x3d::runtime::Component;
using x3d::runtime::Unit;
using x3d::runtime::Meta;
using x3d::runtime::Route; ///< endpoints use DEF-name strings
using x3d::nodes::X3DNode;
using x3d::core::RangeDiagnostic; ///< out-of-range value retained by lenient reads
using x3d::runtime::collectRangeWarnings; ///< range-check a node graph (X3DDocument::rangeWarnings after a parse)
using x3d::runtime::ProtoWarning;
using x3d::core::X3DVersion;          ///< X3DNode::introducedIn(), FieldInfo::since
using x3d::runtime::parseX3DVersion;  ///< "4.1" -> X3DVersion{4, 1}
using x3d::runtime::requiredVersion;  ///< lowest version covering a Scene
using x3d::runtime::versionUsesAbove; ///< authored content newer than a version
using x3d::runtime::hanim::HAnimDiagnostic;
using x3d::runtime::hanim::HAnimName;
using x3d::runtime::hanim::IkJointRotation;
using x3d::runtime::hanim::IkOptions;
using x3d::runtime::hanim::solveJointChainIK; ///< §26.3.3 stiffness-weighted CCD
using x3d::runtime::hanim::humanoidMassProperties; ///< segment mass, centre and inertia
using x3d::runtime::hanim::MassProperties;
using x3d::runtime::hanim::massProperties;
using x3d::runtime::hanim::SegmentPlacement;
using x3d::runtime::hanim::standardJointNames;
using x3d::runtime::hanim::standardSegmentNames;
using x3d::runtime::hanim::standardSiteNames;
using x3d::runtime::hanim::validateHAnim;
using x3d::runtime::validate;          ///< every diagnostic, profile fit, version fit
using x3d::runtime::validateActiveLighting;
using x3d::runtime::ValidateOptions;
using x3d::runtime::ValidationReport;
using x3d::runtime::Diagnostic;
using x3d::runtime::DiagnosticCategory;
using x3d::runtime::DiagnosticSeverity;
using x3d::runtime::categoryName;      ///< stable token, e.g. "route"
using x3d::runtime::severityName;
using x3d::runtime::isValidDefName;
using x3d::runtime::ComponentShortfall;
using x3d::runtime::HostCapabilities;
using x3d::runtime::ComponentPrerequisiteShortfall;
using x3d::runtime::hostPrerequisiteShortfalls;
using x3d::runtime::fittingProfile;    ///< smallest profile covering a Scene
using x3d::runtime::profileShortfalls; ///< components above a profile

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

// Serialization — reflection-driven writers (writeDocument(doc) -> std::string).
using x3d::codec::WriterOptions;
using x3d::codec::XmlWriter;
using x3d::codec::JsonWriter;
using x3d::codec::VrmlWriter;
using x3d::codec::Vrml97Writer;
using x3d::codec::Vrml97WriteWarning;
using x3d::codec::CanonicalXmlWriter;
using x3d::authoring::SceneBuilder; ///< checked scene construction (SceneBuilder.hpp)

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
using x3d::runtime::PickHit;
using x3d::runtime::PickHits;
using x3d::runtime::PickPathStep;
using x3d::runtime::Ray;
using x3d::runtime::Mat4; ///< column-major 4×4
using x3d::runtime::ViewEye; ///< Position and up for RuntimeSession::setViewVolumes
using x3d::runtime::Aabb;

// Session — the recommended entry point
// Owns the document, context and extractor, and wires the standard runtime.
// The context and extractor cannot outlive the owned scene.
//
//   auto session = sdk::RuntimeSession::create(sdk::parseFile("scene.x3dv"));
//   sdk::RenderDelta f0 = session->fullSnapshot();     // upload f0.added
//   while (running) { session->tick(now); auto d = session->delta(); }
using x3d::runtime::RuntimeSession;
using x3d::runtime::SessionOptions;
using x3d::runtime::PhysicsOptions;  ///< SessionOptions::physics: engine and step clock
using x3d::runtime::ScriptOptions;   ///< SessionOptions::scripts: engines, Browser identity, fetch, scene factory
using x3d::runtime::PhysicsBackend;  ///< §37 engine seam (x3d/physics.hpp ships Jolt)
using x3d::runtime::PhysicsSystem;   ///< RuntimeSession::physics()
using x3d::runtime::BodyState;       ///< PhysicsSystem::bodyState()
using x3d::runtime::InteractionOptions;
using x3d::runtime::InteractionTargets;
using x3d::runtime::AnchorActivation;
using x3d::runtime::AnchorActivationHandler;
using x3d::runtime::AnchorCandidateHandler;
using x3d::runtime::NodeId;       ///< generation-checked node identity (idOf/nodeById)
using x3d::runtime::NodePath;     ///< a node's name or position (pathOf/findByPath)
using x3d::runtime::NodePathStep;
using x3d::runtime::FieldValue;     ///< one typed value for every field type
using x3d::runtime::readFieldValue;
using x3d::runtime::findField;      ///< a node's reflected field by X3D name, or null
using x3d::codec::parseFieldValue;  ///< strict text -> FieldValue
using x3d::codec::formatFieldValue;
using x3d::codec::FieldValueParse;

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
/// Model import with built-in glTF and BVH and optional Assimp and USD backends.
namespace importer = x3d::runtime::importer;
using x3d::runtime::importer::importFile; ///< glTF / BVH / OBJ / FBX / USD -> X3D
using x3d::runtime::importer::ImportOptions;
using x3d::runtime::importer::ImportResult;
using x3d::runtime::importer::meshInlineResolver; ///< Inline/InlineGeometry loader that imports mesh files
using x3d::runtime::importer::importGltf; ///< glTF bytes a host fetched -> X3D, used in place
using x3d::runtime::importer::assetResolversWithGltf; ///< asset-policy loaders whose Inlines read glTF
using x3d::runtime::extract::Topology;
using x3d::runtime::extract::MaterialDesc;
using x3d::runtime::extract::MaterialModel;
using x3d::runtime::extract::AlphaMode;
using x3d::runtime::extract::LightDesc;
using x3d::runtime::extract::CameraDesc;
using x3d::runtime::ViewpointDesc;            ///< X3DExecutionContext::viewpoints()
using x3d::runtime::extract::verticalFov;     ///< X3D min-dimension FOV as a vertical angle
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
inline std::optional<TextGlyphRequest>
textGlyphRequest(const X3DNode &node, const FontMetrics &fontMetrics = {}) {
  if (!dynamic_cast<const x3d::nodes::Text *>(&node)) return std::nullopt;

  using x3d::runtime::geombounds::readFontStyleParams;
  using x3d::runtime::geombounds::readTextParams;
  using x3d::runtime::geombounds::utf8ToCodepoints;

  TextGlyphRequest request;
  request.node = &node;
  request.language = readFontStyleParams(node, request.resolvedFamily, request.style,
                                         &request.families)
                         .language;
  request.resolvedFamily = x3d::runtime::extract::resolveFontFamily(
      request.families, request.style, fontMetrics, x3d::runtime::extract::kFontFamilyProbe,
      request.language);

  std::unordered_set<std::uint32_t> seen;
  for (const auto &line : readTextParams(node).strings) {
    for (std::uint32_t codepoint : utf8ToCodepoints(line)) {
      if (seen.insert(codepoint).second) request.codepoints.push_back(codepoint);
    }
  }
  return request;
}

/// Collect one request per reachable Text in forEachNode order, including
/// inactive branches. Keep the scene stable while collecting requests.
inline std::vector<TextGlyphRequest>
textGlyphRequests(const Scene &scene, const FontMetrics &fontMetrics = {}) {
  std::vector<TextGlyphRequest> requests;
  forEachNode(scene, [&](const X3DNode *node) {
    if (auto request = textGlyphRequest(*node, fontMetrics))
      requests.push_back(std::move(*request));
  });
  return requests;
}

// Geospatial worlds retain a constructor-fixed projection through
// SessionOptions::geoProjection or X3DExecutionContext(fields, projection).
// Pure helpers require an explicit projection reference; use
// runtime::geo::builtinProjection() for standalone built-in conversions
// (ADR-0058).

// Script / SAI
// ScriptEngine backend contract: ADR-0022.
// Bind a parsed scene with X3DExecutionContext(doc.scene.authorFields), or let
// an untouched default context bind once at its first scene build. Register
// author fields through that owner and use effectiveFields(node, store).
// ScriptSystem/SaiContext use the bound context; no process-global store exists.
// See ADR-0057 for author-field ownership.
using x3d::runtime::ScriptEngine;
using x3d::runtime::ScriptSystem;
using x3d::runtime::SaiContext;
using x3d::runtime::ScriptHandle; ///< 0 == kInvalidScriptHandle
using x3d::runtime::kInvalidScriptHandle;

} // namespace x3d::sdk

#endif // X3D_SDK_HPP
