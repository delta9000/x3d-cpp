// Attach headless simulation behaviors after building the scene and route graph.
// Navigation is omitted because --move drives the viewer directly.
#ifndef X3D_SIM_RUNTIME_HPP
#define X3D_SIM_RUNTIME_HPP

#include "X3DExecutionContext.hpp"
#include "X3DSceneBridge.hpp"
#include "TimeSensorSystem.hpp"
#include "io/file/FileResolver.hpp"
#include "ViewpointBindSystem.hpp"
#include "X3DParse.hpp"
#include "AssetProtoResolver.hpp"
#include "X3DScene.hpp"

#include "ScriptEngine.hpp"
#include "ScriptSystem.hpp"
#ifdef X3D_SIM_HAVE_SCRIPT
#  include "QuickJsBackend.hpp"
#endif

#include "PhysicsSystem.hpp"
#ifdef X3D_HAVE_PHYSICS
#  include "JoltBackend.hpp"
#endif

#include <memory>
#include <string>
#include <vector>

namespace x3d::sim {

/// Result of wiring the runtime: which optional subsystems actually attached.
struct RuntimeWiring {
  bool scriptEngineLinked = false;  ///< true if a ScriptSystem was attached.
  std::size_t scriptsEnrolled = 0;  ///< Script nodes offered to the engine.
  /// The attached ScriptSystem, for reading each Script's log (null if none).
  std::shared_ptr<x3d::runtime::ScriptSystem> scripts;
};

/// §37: with the Jolt backend linked, attach physics the way RuntimeSession
/// does for SessionOptions::physics. Otherwise this is a no-op.
inline void attachPhysics(x3d::runtime::Scene &scene,
                          x3d::runtime::X3DExecutionContext &ctx) {
#ifdef X3D_HAVE_PHYSICS
  x3d::runtime::attachPhysics(scene, ctx, {std::make_shared<x3d::runtime::JoltBackend>()});
#else
  (void)scene;
  (void)ctx;
#endif
}

/// Optional inputs to attachFullRuntime.
struct RuntimeOptions {
  /// Directory that Script and LoadSensor urls resolve against (and are
  /// confined to, ADR-0038); empty means the current directory.
  std::string resourceDir;
  /// Engines that join the built-in ECMAScript engine (e.g. the external Java
  /// host for `x3d sim --java`). Each Script runs on the engine that loads the
  /// first usable entry of its url.
  std::vector<std::shared_ptr<x3d::runtime::ScriptEngine>> extraScriptEngines;
  /// The scene's document, for Scripts' currentScene version, profile,
  /// components and metadata. Borrowed; null: none.
  x3d::runtime::X3DDocument *document = nullptr;
};

/// Requires ctx.buildSceneGraph(scene) and ctx.buildFrom(scene) to establish
/// the route graph and scene index. Reports optional subsystem attachment.
inline RuntimeWiring attachFullRuntime(x3d::runtime::Scene &scene,
                                       x3d::runtime::X3DExecutionContext &ctx,
                                       const RuntimeOptions &options = {}) {
  namespace detail = runtime::detail;
  namespace io = runtime::io;
#ifdef X3D_SIM_HAVE_SCRIPT
  using runtime::QuickJsBackend;
#endif
  using nodes::X3DNode;
  using runtime::ScriptEngine;
  using runtime::ScriptSystem;
  using runtime::TimeSensorSystem;
  using runtime::attachEventUtilities;
  using runtime::attachFollowers;
  using runtime::attachGeneratedCubeMaps;
  using runtime::attachInterpolators;
  using runtime::attachKeyDeviceSensors;
  using runtime::attachLoadSensors;
  using runtime::attachRenderedTextures;
  using runtime::attachShaders;
  using runtime::attachTextureProjectors;
  using runtime::attachViewDependent;
  using runtime::attachViewpointBind;
  RuntimeWiring wiring;

  // §29.2.5: prepareEvents precedes sensors and cascade delivery.
  // addScriptSystem also wires the post-cascade eventsProcessed hook.
  {
    std::vector<std::shared_ptr<ScriptEngine>> engines;
#ifdef X3D_SIM_HAVE_SCRIPT
    engines.push_back(std::make_shared<QuickJsBackend>());
#endif
    engines.insert(engines.end(), options.extraScriptEngines.begin(), options.extraScriptEngines.end());
    if (!engines.empty()) {
      // Resolve Script URLs and autoRefresh requests within activeConfineRoot.
      // See ADR-0038 for path confinement.
      auto scriptSys = std::make_shared<ScriptSystem>(
          engines.front(), "x3d-sim", "4.0", io::file::makeFileResolver(options.resourceDir));
      for (std::size_t i = 1; i < engines.size(); ++i) scriptSys->addEngine(engines[i]);
      // Browser.createX3DFromString / createVrmlFromString parse through the SDK.
      scriptSys->setSceneFactory(x3d::codec::makeStringSceneFactory());
      // Browser.currentScene; createX3DFromURL fetches through the resolver.
      scriptSys->setScene(&scene);
      scriptSys->setDocument(options.document);
      scriptSys->setProtoResolver(x3d::codec::protoResolverFrom(io::file::makeFileResolver(options.resourceDir)));
      wiring.scriptsEnrolled += ScriptSystem::attachTo(scriptSys, scene, ctx);
      wiring.scriptEngineLinked = true;
      wiring.scripts = scriptSys;
    }
  }

  // §8: one system services every TimeSensor.
  {
    auto tss = std::make_shared<TimeSensorSystem>();
    detail::forEachNode(scene, [&](X3DNode *n) { tss->attach(n, ctx); });
    ctx.addSystem(tss);
  }

  // §19 interpolators, §30 event utilities, §22/§23 view-dependent systems,
  // and §21 key sensors.
  attachInterpolators(scene, ctx);
  attachFollowers(scene, ctx);
  attachEventUtilities(scene, ctx);
  // §23.3.1: viewpoint jumps and bind transitions, ahead of the viewer readers
  // and after the cascade.
  ctx.addSystem(attachViewpointBind(ctx));
  attachViewDependent(scene, ctx);
  attachKeyDeviceSensors(scene, ctx);

  // §9: LoadSensor watches local files confined to activeConfineRoot.
  // See ADR-0038 for path confinement.
  attachLoadSensors(scene, ctx, io::file::makeFileResolver(options.resourceDir));

  // §31: validate shader structure without compilation.
  attachShaders(scene, ctx);

  // §34.4.2: update NEXT_FRAME_ONLY to NONE.
  attachGeneratedCubeMaps(scene, ctx);
  // §18.4.7: RenderedTexture capture schedule and isActive.
  attachRenderedTextures(scene, ctx);
  attachTextureProjectors(scene, ctx);

  attachPhysics(scene, ctx);

  return wiring;
}

}  // namespace x3d::sim

#endif  // X3D_SIM_RUNTIME_HPP
