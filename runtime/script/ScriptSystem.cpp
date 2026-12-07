#include "ScriptSystem.hpp"

#include "X3DSceneBridge.hpp"

namespace x3d::runtime {

std::size_t ScriptSystem::attachTo(const std::shared_ptr<ScriptSystem> &system, Scene &scene,
                                   X3DExecutionContext &ctx) {
  // Collect first: an initialize() may add or remove nodes, which a walk in
  // progress must not see.
  std::vector<std::shared_ptr<X3DNode>> found;
  detail::forEachNode(scene, [&](X3DNode *n) {
    if (dynamic_cast<const x3d::nodes::Script *>(n))
      if (auto owned = ctx.sceneNodeRef(n)) found.push_back(std::move(owned));
  });
  ctx.addScriptSystem(system);
  for (const auto &node : found)
    if (ctx.sceneNodeRef(node.get()) == node) system->attach(node.get(), ctx);
  return found.size();
}

} // namespace x3d::runtime
