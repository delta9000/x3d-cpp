// Drive an execution context and read what to draw. Link x3d_cpp::sdk.
// x3d/session.hpp adds RuntimeSession, which owns the pieces used here.
// Value types (SFVec3f, SFRotation, MFString) are in x3d::core and node classes
// in x3d::nodes.
#ifndef X3D_SDK_EXTRACT_HPP
#define X3D_SDK_EXTRACT_HPP

#include "x3d/document.hpp"

#include "Aabb.hpp"
#include "AssetResolver.hpp"
#include "CameraFit.hpp"
#include "Visibility.hpp"
#include "DirtyTracker.hpp"
#include "FontMetrics.hpp"
#include "EnvironmentLight.hpp"
#include "GltfWriter.hpp"
#include "Mat4.hpp"
#include "MeshBuilder.hpp"
#include "NavigationMode.hpp"
#include "PackedMesh.hpp"
#include "Particles.hpp"
#include "PickSystem.hpp"
#include "Ray.hpp"
#include "RenderItem.hpp"
#include "SceneExtractor.hpp"
#include "SplatLod.hpp"
#include "SplatProjection.hpp"
#include "TextGlyphRequest.hpp"
#include "TextureOutputs.hpp"
#include "TextureResolver.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "X3DSystem.hpp"

#include <any>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace x3d::sdk {

// ── Node inspection ─────────────────────────────────────────────── [EXPERIMENTAL]
/// Visit each reachable node once, before its children, in reflected field
/// order. Includes inactive branches, loaded Inline children, PROTO peers, and the
/// nodes in author fields of shaders;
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

// ── Execution context ───────────────────────────────────────────────────────
// RuntimeSession (x3d/session.hpp) builds one of these for you. To drive it
// directly, construct one per loaded document and set it up in this order:
//   ctx.buildSceneGraph(doc.scene);           // transforms, bindings, pick tree
//   ctx.buildFrom(doc.scene);                 // DEF-named ROUTEs
//   sdk::attachStandardRuntime(doc.scene, ctx); // built-in behaviors
//   ctx.addSystem(...);                       // your own, before the first tick
// Then each frame: set inputs, ctx.tick(now) with now in seconds, read results.
using x3d::runtime::X3DExecutionContext;
using x3d::runtime::attachStandardRuntime; ///< TimeSensors, interpolators, sensors, LOD and the rest
using x3d::runtime::attachInteraction;     ///< pointing sensors, Anchors, navigation
using x3d::runtime::InteractionOptions;    ///< which of those three to install
using x3d::runtime::System;                ///< base class of a host-written behavior
using x3d::runtime::BridgeResult;          ///< ROUTEs bound and rejected
using x3d::runtime::RouteError;            ///< one rejected ROUTE and the reason

// Field writes and events
using x3d::runtime::FieldWriteResult; ///< what writeField() and postEvent() report
using x3d::runtime::fieldWriteResultName;
using x3d::runtime::FieldAddress;     ///< a node and one of its field names
using x3d::runtime::DirtyTracker;     ///< nodes changed by the latest tick

// Host input, set between ticks
using x3d::runtime::Ray;              ///< world-space, for setPointer() and pick()
using x3d::runtime::PointerState;     ///< LayerRay is its entry for one layer
using x3d::runtime::KeyState;         ///< X3DExecutionContext::keys()
using x3d::runtime::kModifierShift;   ///< bits for setPointerModifiers()
using x3d::runtime::kModifierCtrl;
using x3d::runtime::kModifierAlt;
using x3d::runtime::layout::Surface;  ///< drawing surface size for setSurface()
using x3d::runtime::ViewVolume;       ///< one view for setViews()
using x3d::runtime::ViewEye;          ///< eye position and up vector of a view
using x3d::runtime::ViewPixels;       ///< pixel size of a view
using x3d::runtime::ClipDepth;        ///< depth range of a projection matrix

// Results
using x3d::runtime::PickResult;
using x3d::runtime::Mat4; ///< column-major 4x4
using x3d::runtime::Aabb;
using x3d::runtime::ViewpointDesc;      ///< one entry of viewpoints()
using x3d::runtime::ViewpointGroupDesc; ///< a ViewpointGroup around it

// ── Render feed ─────────────────────────────────────────────────────────────
// In-process descriptors, not a wire or ABI contract. The rules for reading
// them are in docs/wiki/reference/native-host-contract.md.
using x3d::runtime::extract::SceneExtractor;
using x3d::runtime::extract::RenderDelta;           ///< what changed since the last read
using x3d::runtime::extract::ReplacementReason;     ///< why a delta replaced every item
using x3d::runtime::extract::replacementReasonName;
using x3d::runtime::extract::RenderItem;            ///< one placement to draw
using x3d::runtime::extract::RenderItemId;          ///< dense handle, local to a baseline
using x3d::runtime::extract::kInvalidRenderItemId;
using x3d::runtime::extract::PathKey;               ///< root-to-shape node chain
using x3d::runtime::extract::PathKeyHash;
using x3d::runtime::extract::PathKeyEqual;
using x3d::runtime::extract::GeomId;                ///< key for a mesh upload cache
using x3d::runtime::extract::GeomIdHash;

// Meshes
using x3d::runtime::extract::MeshBuildOptions; ///< tessellation, fonts, shaders, limits
using x3d::runtime::extract::MeshData;
using x3d::runtime::extract::MeshRef;          ///< shared, immutable MeshData
using x3d::runtime::extract::Topology;
using x3d::runtime::extract::PackedMesh;       ///< host-supplied binary geometry
using x3d::runtime::extract::PackedMeshRef;
using x3d::runtime::extract::unpackMesh;       ///< PackedMesh -> MeshData
using x3d::runtime::extract::ExternalGeometryRequest; ///< MeshBuildOptions::externalGeometryResolver
using x3d::runtime::extract::ExternalGeometryResult;
using x3d::runtime::extract::ParticleDesc;     ///< RenderItem::particles
using x3d::runtime::extract::ParticleGeometry;
using x3d::runtime::extract::ParticleFrame;    ///< live particles of this tick
using x3d::runtime::extract::SplatData;        ///< X3D 4.1 GaussianSplats (MeshData::splats)
using x3d::runtime::extract::ProjectedSplat;   ///< a splat in screen space
using x3d::runtime::extract::projectSplats;    ///< sorted screen-space splats for a camera

// Materials
using x3d::runtime::extract::MaterialDesc;
using x3d::runtime::extract::MaterialModel;
using x3d::runtime::extract::AlphaMode;
using x3d::runtime::extract::PhongParams;
using x3d::runtime::extract::PhysicalParams;
using x3d::runtime::extract::LinePropertiesDesc;
using x3d::runtime::extract::PointPropertiesDesc;
using x3d::runtime::extract::FillPropertiesDesc;
using x3d::runtime::extract::AcousticDesc;
using x3d::runtime::extract::ClipPlaneDesc;     ///< an entry of RenderItem::clipPlanes
using x3d::runtime::extract::ClipPlaneList;
using x3d::runtime::extract::ShaderProgramDesc; ///< RenderItem::shaderProgram
using x3d::runtime::extract::ShaderStageDesc;
using x3d::runtime::extract::ShaderFieldBinding;

// Lights and environment
using x3d::runtime::extract::LightDesc;
using x3d::runtime::extract::LightFrame;           ///< immutable lights and per-item light sets
using x3d::runtime::extract::lightApplies;         ///< whether a light reaches an item
using x3d::runtime::extract::lightFalloff;         ///< attenuation and spot factor at a point
using x3d::runtime::extract::EnvironmentLightDesc; ///< X3D 4.1 EnvironmentLight
using x3d::runtime::extract::environmentLightApplies;
using x3d::runtime::extract::ProjectorDesc;        ///< §42 texture projector
using x3d::runtime::extract::projectorApplies;
using x3d::runtime::extract::BackgroundDesc;
using x3d::runtime::extract::FogDesc;              ///< bound Fog (§24.4.2)
using x3d::runtime::extract::LocalFogDesc;         ///< an entry of snapshotLocalFogs()

// Cameras, layers and viewports
using x3d::runtime::extract::CameraDesc;
using x3d::runtime::extract::HostProjection;    ///< CameraDesc::projection for a registered view
using x3d::runtime::extract::projection;        ///< GL projection matrix for a CameraDesc
using x3d::runtime::extract::reverseProjection; ///< the same with reversed depth
using x3d::runtime::extract::verticalFov;       ///< X3D min-dimension FOV as a vertical angle
using x3d::runtime::extract::lookAt;            ///< world->camera matrix from eye and target
using x3d::runtime::extract::fitClipPlanes;     ///< near/far that cover a bounding box
using x3d::runtime::extract::fitCamera;         ///< view-all camera for a bounding box
using x3d::runtime::extract::offAxisView;
using x3d::runtime::extract::offAxisProjection;
using x3d::runtime::extract::reverseOffAxisProjection;
using x3d::runtime::extract::Frustum;
using x3d::runtime::extract::LayerDesc;         ///< an entry of layers(), bottom first
using x3d::runtime::extract::ViewportFractions; ///< part of the surface, 0 to 1
using x3d::runtime::extract::ViewportRegion;    ///< the same in pixels
using x3d::runtime::extract::viewportRegion;    ///< RenderItem::viewport -> pixels
using x3d::runtime::extract::clipRegion;        ///< RenderItem::clip -> scissor pixels
using x3d::runtime::extract::cameraRay;         ///< world ray through a pixel, for setPointer()

// Images the host draws, and other scene descriptions
using x3d::runtime::extract::RenderedTextureDesc;    ///< X3D 4.1 RenderedTexture scene
using x3d::runtime::extract::GeneratedCubeMapDesc;   ///< GeneratedCubeMapTexture to draw
using x3d::runtime::extract::BoundingBoxDisplayDesc; ///< bboxDisplay box to draw
using x3d::runtime::extract::DisPduVisualDesc;       ///< radio PDU to visualize
using x3d::runtime::extract::GeoMetadataDesc;        ///< geospatial summary and links
using x3d::runtime::extract::MovieDesc;              ///< A MovieTexture and the time it shows
using x3d::runtime::extract::FontLibraryDesc;        ///< X3D 4.1 FontLibrary for the font backend

// Binary glTF export
using x3d::runtime::extract::writeGlb; ///< render items -> binary glTF 2.0
using x3d::runtime::extract::GltfWriteOptions;
using x3d::runtime::extract::GltfWriteReport;
using x3d::runtime::extract::GltfSceneExtras; ///< lights, cameras, environment, animations
using x3d::runtime::extract::gltfExtrasFrom;

// ── Host resources ──────────────────────────────────────────────────────────
// Byte loading (ADR-0023). A render-time callback may return Pending and is
// asked again on a later frame. A Pending Inline loads on a later session
// tick; a Pending top-level EXTERNPROTO makes the load report
// LoadResult::Status::Pending (ADR-0101).
using x3d::runtime::extract::AssetResolver;
using x3d::runtime::extract::AssetResolverWithBase; ///< [EXPERIMENTAL] also gets the source base (ADR-0063)
using x3d::runtime::extract::AssetResult;
using x3d::runtime::extract::AssetStatus;
using x3d::runtime::extract::AssetKind;
using x3d::runtime::extract::ResourceRequest;
using x3d::runtime::extract::ResourceDiagnostic;

// Image decoding: the host returns RGBA pixels, kept on TextureRef (ADR-0024).
using x3d::runtime::extract::TextureResolver;
using x3d::runtime::extract::TextureResolverWithBase; ///< [EXPERIMENTAL] also gets the source base (ADR-0063)
using x3d::runtime::extract::TexturePixelResult;
using x3d::runtime::extract::TexturePixels;
using x3d::runtime::extract::TexturePixelsRef; ///< shared, immutable TexturePixels
using x3d::runtime::extract::TextureResolveStatus;
using x3d::runtime::extract::TextureRef; ///< an entry of MaterialDesc::textures
using x3d::runtime::extract::SamplerParams;
using x3d::runtime::extract::ExtendedSamplerParams; ///< TextureRef::extSampler
using x3d::runtime::extract::BoundaryMode;
using x3d::runtime::extract::MagFilter;
using x3d::runtime::extract::MinFilter;
using x3d::runtime::extract::TextureCompression;
// X3D 4.1 texture load outputs (width/height/colorDepth, depth, hasSound).
// RuntimeSession reports these itself.
using x3d::runtime::extract::TextureLoadInfo;
using x3d::runtime::extract::TextureLoad;
using x3d::runtime::extract::colorDepthOf;
using x3d::runtime::extract::reportTextureLoaded;
using x3d::runtime::extract::reportTextureLoads;
using x3d::runtime::extract::reportMovieHasSound;

// Fonts: the host supplies glyph metrics, the SDK lays Text out (ADR-0025).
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
// The glyphs that each Text needs, for a host that builds its atlas ahead.
using x3d::runtime::extract::TextGlyphRequest;
using x3d::runtime::extract::textGlyphRequest;
using x3d::runtime::extract::textGlyphRequests;

} // namespace x3d::sdk

#endif // X3D_SDK_EXTRACT_HPP
