#include "RuntimeSession.hpp"
#include "TextureOutputs.hpp"

#include <exception>

namespace x3d::runtime {

RuntimeSession::~RuntimeSession() {
  if (!ctx_.retireCallbacks()) std::terminate();
}

void RuntimeSession::tick(double now) { tick(now, nullptr, {}); }

X3DExecutionContext &RuntimeSession::context() { return ctx_; }

const X3DExecutionContext &RuntimeSession::context() const { return ctx_; }

extract::SceneExtractor &RuntimeSession::extractor() { return extractor_; }

const extract::SceneExtractor &RuntimeSession::extractor() const { return extractor_; }

Scene &RuntimeSession::scene() { return doc_.scene; }

const Scene &RuntimeSession::scene() const { return doc_.scene; }

X3DDocument &RuntimeSession::document() { return doc_; }

const X3DDocument &RuntimeSession::document() const { return doc_; }

NodeId RuntimeSession::idOf(const X3DNode *node) { return ctx_.idOf(node); }

NodeId RuntimeSession::idOf(const std::shared_ptr<X3DNode> &node) { return ctx_.idOf(node); }

X3DNode *RuntimeSession::nodeById(NodeId id) const { return ctx_.nodeById(id); }

std::optional<NodePath> RuntimeSession::pathOf(const X3DNode *node) const {
  return x3d::runtime::pathOf(doc_.scene, node);
}

X3DNode *RuntimeSession::findByPath(const NodePath &path) const {
  return x3d::runtime::findByPath(doc_.scene, path);
}

const BridgeResult &RuntimeSession::routes() const { return bridge_; }

const std::shared_ptr<PhysicsSystem> &RuntimeSession::physics() const { return physics_; }

const std::shared_ptr<ScriptSystem> &RuntimeSession::scripts() const { return scripts_; }

const std::shared_ptr<NavigationSystem> &RuntimeSession::navigation() const { return nav_; }

std::vector<X3DNode *> RuntimeSession::pointingSensors(const PickResult &pick) const {
  return resolvePointingSensors(pick);
}

InteractionTargets RuntimeSession::interactionTargets(const PickResult &pick) const {
  return resolveInteractionTargets(ctx_, pick);
}

void RuntimeSession::reportTextureLoads() {
  extract::reportTextureLoads(ctx_, extractor_.takeTextureLoads());
}

} // namespace x3d::runtime
