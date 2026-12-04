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
#include "X3DScene.hpp"
#include "x3d/nodes/CollisionSensor.hpp"
#include "x3d/nodes/RigidBodyCollection.hpp"
#include "x3d/nodes/Script.hpp"

#include "ScriptEngine.hpp"
#include "ScriptSystem.hpp"
#ifdef X3D_SIM_HAVE_SCRIPT
#  include "EcmaScriptBackend.hpp"
#endif

#ifdef X3D_HAVE_PHYSICS
#  include "JoltBackend.hpp"
#  include "PhysicsSystem.hpp"
#endif

#include <memory>
#include <string>
#include <vector>

namespace x3d::sim {

/// Result of wiring the runtime: which optional subsystems actually attached.
struct RuntimeWiring {
  bool scriptEngineLinked = false;  ///< true if a ScriptSystem was attached.
  std::size_t scriptsEnrolled = 0;  ///< Script nodes offered to the engine.
};

/// §37: with physics enabled, enroll CollisionSensors before RigidBodyCollections so
/// contact reporting is ready for the first update. Otherwise this is a no-op.
inline void attachPhysics(x3d::runtime::Scene &scene,
                          x3d::runtime::X3DExecutionContext &ctx) {
#ifdef X3D_HAVE_PHYSICS
  using namespace x3d::runtime;
  // Avoid adding a physics tick system when no RigidBodyCollection is present.
  std::vector<X3DNode *> collections;
  std::vector<X3DNode *> sensors;
  detail::forEachNode(scene, [&](X3DNode *n) {
    if (!n) return;
    if (dynamic_cast<const x3d::nodes::RigidBodyCollection *>(n) != nullptr) collections.push_back(n);
    else if (dynamic_cast<const x3d::nodes::CollisionSensor *>(n) != nullptr) sensors.push_back(n);
  });
  if (!collections.empty()) {
    auto backend = std::make_shared<JoltBackend>();
    auto physics = std::make_shared<PhysicsSystem>(backend);
    // Enroll CollisionSensors first so the reporter is ready before the first
    // update() drains contacts (attach order: sensors then collections).
    for (X3DNode *n : sensors) physics->attach(n, ctx);
    for (X3DNode *n : collections) physics->attach(n, ctx);
    ctx.addSystem(physics);
  }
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
};

/// Requires ctx.buildSceneGraph(scene) and ctx.buildFrom(scene) to establish
/// the route graph and scene index. Reports optional subsystem attachment.
inline RuntimeWiring attachFullRuntime(x3d::runtime::Scene &scene,
                                       x3d::runtime::X3DExecutionContext &ctx,
                                       const RuntimeOptions &options = {}) {
  using namespace x3d::runtime;
  RuntimeWiring wiring;

  // §29.2.5: prepareEvents precedes sensors and cascade delivery.
  // addScriptSystem also wires the post-cascade eventsProcessed hook.
  {
    std::vector<std::shared_ptr<ScriptEngine>> engines;
#ifdef X3D_SIM_HAVE_SCRIPT
    engines.push_back(std::make_shared<EcmaScriptBackend>());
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
      detail::forEachNode(scene, [&](X3DNode *n) {
        if (n && dynamic_cast<const x3d::nodes::Script *>(n) != nullptr) {
          scriptSys->attach(n, ctx);
          ++wiring.scriptsEnrolled;
        }
      });
      ctx.addScriptSystem(scriptSys);
      wiring.scriptEngineLinked = true;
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

  // §23.3.1: apply viewpoint jumps and bind transitions after the cascade.
  attachViewpointBind(ctx);

  attachPhysics(scene, ctx);

  return wiring;
}

}  // namespace x3d::sim

#endif  // X3D_SIM_RUNTIME_HPP
