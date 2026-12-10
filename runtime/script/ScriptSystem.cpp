#include "ScriptSystem.hpp"

#include "X3DSceneBridge.hpp"
#include "InlineExpand.hpp"

namespace x3d::runtime {

ModelCapabilities ScriptSystem::sceneCapabilitiesFor(const X3DNode *script,
                                                    const X3DExecutionContext &ctx) const {
  if (!scene_) return {};
  const auto owner = ctx.sceneNodeRef(script);
  const auto &scope = inline_detail::containingScene(*scene_, owner);
  return {scope.sourceProfile, scope.sourceVersion, scope.sourceComponents};
}

std::size_t ScriptSystem::attachTo(const std::shared_ptr<ScriptSystem> &system, Scene &scene,
                                   X3DExecutionContext &ctx) {
  // Collect first: an initialize() may add or remove nodes, which a walk in
  // progress must not see.
  std::vector<std::shared_ptr<X3DNode>> found;
  detail::forEachLiveNode(scene, ctx, [&](X3DNode *n) {
    if (dynamic_cast<const x3d::nodes::Script *>(n))
      if (auto owned = ctx.sceneNodeRef(n)) found.push_back(std::move(owned));
  });
  ctx.addScriptSystem(system);
  for (const auto &node : found)
    if (ctx.sceneNodeRef(node.get()) == node) system->attach(node.get(), ctx);
  // §29.2.3: the events initialize() sends have timestamps less than any other
  // event of the Script, so they are delivered now, in a cascade of their own
  // stamped just before now() (the first tick may come at now() itself), and
  // not in the first tick's, where an event of that tick to the same field
  // would be dropped as a second event in one timestamp.
  if (!found.empty()) {
    ctx.processBeforeNow([&] { system->runEventsProcessed(ctx); });
  }
  return found.size();
}

} // namespace x3d::runtime
