// X3DSceneBridge.hpp
// Bridges a parsed Scene's DEF-named ROUTEs onto the pointer-based EventGraph
// held by an X3DExecutionContext, and wires the standard behavior systems.
// Reflection-driven: direction and type checks come from the nodes' FieldTables.
// The definitions live in X3DSceneBridge.cpp; include a system's own header to
// use the system objects these functions return.
#ifndef X3D_RUNTIME_SCENE_BRIDGE_HPP
#define X3D_RUNTIME_SCENE_BRIDGE_HPP

#include "AnchorSystem.hpp"       // AnchorActivationHandler, AnchorSystem::AnchorHandler
#include "AssetResolver.hpp"      // extract::AssetResolver, AssetResolverWithBase
#include "InlineResolver.hpp"
#include "FontMetrics.hpp"        // extract::FontMetrics
#include "ShaderOptions.hpp"      // extract::ShaderOptions
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


class LoadSensorSystem;
class ShaderSystem;
class TextureProjectorSystem;
class TextSystem;
class GeneratedCubeMapSystem;
class UrlRefreshSystem;
class RenderedTextureSystem;
class ParticleSystemSim;
class DisSystem;
namespace dis { class Network; }
class NavigationSystem;

/**
 * @brief One rejected ROUTE plus a human-readable reason.
 * @details `index` is the position within the route collection identified by
 *          `scope`, so a caller can correlate it with its source.
 */
struct RouteError {
  enum class Scope { Scene, ProtoBody, Inline };
  std::size_t index = 0;
  std::string reason;    // human-readable explanation
  Scope scope = Scope::Scene;
};

/**
 * @brief Outcome of bridging a Scene's routes onto an execution context.
 * @details `routesAdded` counts the edges actually registered with the
 *          context. `rejected` lists routes that failed validation (unknown
 *          field / wrong direction / type mismatch) and were not added. Routes
 *          with an unresolved endpoint (forward-ref / IMPORTed / unknown DEF)
 *          are skipped silently — they affect neither count, matching the
 *          serialization tolerance for dangling DEF names.
 */
struct BridgeResult {
  std::size_t routesAdded = 0;
  std::vector<RouteError> rejected;

  bool ok() const { return rejected.empty(); }
};

/**
 * @brief Resolve a Scene's DEF-named ROUTEs to endpoints and populate `ctx`.
 * @details Calls `scene.resolveRoutes()` to refresh each Route's from/to
 *          weak_ptrs from the DEF table, then for every route, in order:
 *
 *          1. Unresolved endpoint (from/to weak_ptr expired) -> skipped
 *             silently; not counted, not rejected.
 *          2. Unknown field on either endpoint -> rejected.
 *          3. Direction: source must be outputOnly/inputOutput, sink must be
 *             inputOnly/inputOutput -> else rejected.
 *          4. Type: from.type must equal to.type (X3D performs no implicit
 *             field-type coercion across a ROUTE) -> else rejected.
 *
 *          Declared PROTO interface fields take precedence over fields on an
 *          expanded primary and may fan out through multiple is targets.
 *          Pre-resolved PROTO and Inline routes undergo the same physical
 *          endpoint checks; their diagnostic indices use their own scope.
 *
 *          Valid routes are added via `ctx.addRoute()` using the resolved raw
 *          node pointers; the context observes the nodes (the Scene owns their
 *          lifetime). Never throws on a bad route — diagnostics are returned.
 */
BridgeResult buildRoutes(Scene &scene, X3DExecutionContext &ctx);

namespace detail {

/// Visit every node reachable from `scene` exactly once (DEF/USE-shared nodes
/// are visited once), descending the generic SFNode/MFNode field slots — the
/// Visited-set guards against shared
/// subgraphs and cycles. `f` receives each raw node pointer.
void forEachNode(const Scene &scene, const std::function<void(X3DNode *)> &f);
void forEachLiveNode(const Scene &scene, const X3DExecutionContext &ctx,
                     const std::function<void(X3DNode *)> &f);

/// While alive, forEachLiveNode on this thread visits a node list collected
/// once instead of walking the scene again for every system an attach pass
/// installs. The list is retaken when the context's topology revision or the
/// scene's root counts move, so an edit inside the scope is still seen.
class SceneNodeListScope {
public:
  SceneNodeListScope(const Scene &scene, const X3DExecutionContext &ctx);
  SceneNodeListScope(const Scene &scene, const X3DExecutionContext &ctx,
                     std::vector<X3DNode *> initial);
  ~SceneNodeListScope();
  SceneNodeListScope(const SceneNodeListScope &) = delete;
  SceneNodeListScope &operator=(const SceneNodeListScope &) = delete;
  /// The current list for this pair, or null for another pair. An absent
  /// required kind mask returns an empty list; zero requests every node.
  const std::vector<X3DNode *> *nodes(const Scene &scene, const X3DExecutionContext &ctx,
                                      std::uint64_t requiredKinds = 0);

private:
  const Scene &scene_;
  const X3DExecutionContext &ctx_;
  SceneNodeListScope *previous_;
  std::vector<X3DNode *> nodes_;
  std::uint64_t kinds_ = 0, revision_ = 0;
  std::size_t roots_ = 0, peers_ = 0;
  bool valid_ = false;
};

/// Add the scene ROUTEs at `indices` (into `scene.routes`) whose endpoints are
/// bound now, with buildRoutes' checks; rejections go to `result`. Used when a
/// runtime Inline load binds an IMPORTed endpoint.
void bridgeSceneRoutes(Scene &scene, X3DExecutionContext &ctx,
                       const std::vector<std::size_t> &indices, BridgeResult &result);

} // namespace detail

/// Call after buildSceneGraph. Kept here to avoid an include cycle with ViewDependentSystem.
void attachViewDependent(Scene &scene, X3DExecutionContext &ctx);

/// Call after buildSceneGraph; each system filters attachments by node type.
void attachInterpolators(Scene &scene, X3DExecutionContext &ctx);

/// §39: call after buildSceneGraph; each follower system filters attachments by node type.
void attachFollowers(Scene &scene, X3DExecutionContext &ctx);

/// §30: call after buildSceneGraph; each system filters attachments by node type.
void attachEventUtilities(Scene &scene, X3DExecutionContext &ctx);

/// §21: call after buildSceneGraph; keyboard events drive the attached sensors.
void attachKeyDeviceSensors(Scene &scene, X3DExecutionContext &ctx);

/**
 * Call after buildSceneGraph. A null resolver reports Failed; inject a backend
 * for byte loading. Returns the system for policy hooks and retains a scene observer.
 * Local-file resolvers must confine paths; see ADR-0038.
 */
std::shared_ptr<LoadSensorSystem>
attachLoadSensors(Scene &scene, X3DExecutionContext &ctx,
                  extract::AssetResolver resolver = nullptr,
                  extract::AssetResolverWithBase resolverWithBase = {},
                  std::string baseUrl = {});

/**
 * @brief §31 shader selection events: one ShaderSystem over every Appearance,
 *        shader and part in `scene`, emitting isSelected/isValid and honoring
 *        activate. Pass the same ShaderOptions the extractor uses
 *        (MeshBuildOptions::shaders) so both agree on the selection.
 */
std::shared_ptr<ShaderSystem>
attachShaders(Scene &scene, X3DExecutionContext &ctx,
              extract::ShaderOptions options = {});

/**
 * @brief §42 texture projectors: emit aspectRatio for PixelTexture images.
 */
std::shared_ptr<TextureProjectorSystem>
attachTextureProjectors(Scene &scene, X3DExecutionContext &ctx);

/**
 * @brief §15.4.2 Text outputs: origin, lineBounds and textBounds on each
 *        redraw, laid out with `metrics` (pass the extractor's
 *        MeshBuildOptions::fontMetrics; empty is the monospace stub the
 *        extractor uses then). RuntimeSession sets its own.
 */
std::shared_ptr<TextSystem> attachText(Scene &scene, X3DExecutionContext &ctx,
                                       extract::FontMetrics metrics = {});

/**
 * @brief §9.3.2 autoRefresh / autoRefreshTimeLimit for every url node but
 *        Script (ScriptSystem refreshes Script). Install it before the loaders
 *        (attachStandardRuntime does), so a refresh lands in the tick it is due.
 */
std::shared_ptr<UrlRefreshSystem> attachUrlRefresh(Scene &scene, X3DExecutionContext &ctx);

/**
 * @brief §34.4.2 GeneratedCubeMapTexture: reset `update` `NEXT_FRAME_ONLY` to
 *        `NONE` at the start of the frame after the one that rendered it.
 */
std::shared_ptr<GeneratedCubeMapSystem>
attachGeneratedCubeMaps(Scene &scene, X3DExecutionContext &ctx);

/**
 * @brief §18.4.7 RenderedTexture (X3D 4.1): per-tick capture schedule and
 *        isActive, read by SceneExtractor::renderedTextures().
 */
std::shared_ptr<RenderedTextureSystem>
attachRenderedTextures(Scene &scene, X3DExecutionContext &ctx);

/**
 * @brief §40 ParticleSystems: the particle simulation, stepped after each
 *        tick's cascade, with particle surfaces offered to picking. Read the
 *        live particles with ParticleSystemSim::frame().
 */
std::shared_ptr<ParticleSystemSim>
attachParticleSystems(Scene &scene, X3DExecutionContext &ctx);

/**
 * @brief §28 DIS: EspduTransform, ReceiverPdu, SignalPdu, TransmitterPdu and
 *        DISEntityManager over `network` (null: standAlone behaviour until
 *        DisSystem::setNetwork supplies one).
 */
std::shared_ptr<DisSystem>
attachDis(Scene &scene, X3DExecutionContext &ctx, std::shared_ptr<dis::Network> network = nullptr);

/**
 * Attach standard behavior systems after buildSceneGraph and buildFrom (for ROUTEs).
 * TimeSensor precedes interpolators so fraction events propagate in the same tick.
 * Add Script/Physics and pointer interaction separately.
 * A null assetResolver uses the IO-free failed-loading stub.
 *
 * One mutable node graph belongs to one live activation. Installed input handlers
 * hold weak activation/system guards; retirement leaves retained nodes inert and
 * preserves replacement callbacks. Custom handlers must use ctx.guardCallback.
 * Retire or destroy only outside runtime calls and callbacks.
 */
void attachStandardRuntime(Scene &scene, X3DExecutionContext &ctx,
                           extract::AssetResolver assetResolver = nullptr,
                           InlineResolver inlineResolver = {},
                           std::string baseUrl = {},
                           extract::ShaderOptions shaderOptions = {},
                           extract::AssetResolverWithBase assetResolverWithBase = {});

struct InteractionOptions {
  bool pointingSensors = false;
  bool anchors = false;
  bool navigation = false;
};

/// Install selected SDK systems in arbitration order: pointing sensors,
/// Anchors, navigation. Call after buildSceneGraph(scene), before the first tick.
/// Repeated calls add only missing systems and keep the installed Anchor policy.
/// `baseUrl` is the fallback directory for Anchors without a recorded source.
/// Keep `scene` alive while its installed Anchor system can be ticked.
/// Returns the NavigationSystem when requested, or a null handle otherwise.
std::shared_ptr<NavigationSystem>
attachInteraction(Scene &scene, X3DExecutionContext &ctx, InteractionOptions options,
                  AnchorActivationHandler anchorHandler = {}, std::string baseUrl = {});

/// Compatibility helper for installing pointing-device sensors alone.
void attachPointingSensors(Scene &scene, X3DExecutionContext &ctx);

/// Compatibility helper for installing all three interaction systems.
std::shared_ptr<NavigationSystem>
attachInteractive(Scene &scene, X3DExecutionContext &ctx,
                  AnchorSystem::AnchorHandler anchorHandler = {});

/// Enabled pointing sensors tied at the lowest scope of `pick`
/// (PointingSensorSystem::resolve); empty on a miss.
std::vector<X3DNode *> resolvePointingSensors(const PickResult &pick);

/// Candidate targets on a pick path for the installed SDK interaction systems.
/// Nodes are borrowed from the scene. On a fresh press the sensors win if both
/// entries are populated; the Anchor also requires release over the same Anchor.
struct InteractionTargets {
  std::vector<X3DNode *> sensors;
  X3DNode *anchor = nullptr;
};

/// Geometric query using the same resolvers as activation. No input state changes.
InteractionTargets resolveInteractionTargets(const X3DExecutionContext &ctx,
                                             const PickResult &pick);

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SCENE_BRIDGE_HPP
