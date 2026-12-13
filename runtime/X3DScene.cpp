#include "X3DScene.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

namespace x3d::runtime {

const ProtoInstance *Scene::instanceAtPlacement(const X3DNode *node) const {
  for (const auto &instance : protoInstances)
    if (auto placed = instance.placementTemplate.lock();
        placed && placed.get() == node)
      return &instance;
  return nullptr;
}

bool Scene::canResumeExternProtos() const {
  std::unordered_set<std::string_view> resumable;
  for (const auto &entry : pendingExternInstances) resumable.insert(entry.pendingUrl);
  return !resumable.empty() && std::ranges::all_of(pendingExternProtos,
      [&](const auto &url) { return resumable.contains(url); });
}

void Scene::recordChildField(const X3DNode *parent, const std::string &field) {
  if (!parent || field.empty()) return;
  auto &order = childFieldOrder[parent];
  for (const std::string &f : order)
    if (f == field) return;
  order.push_back(field);
}

std::shared_ptr<X3DNode> Scene::define(const std::string &name,
                                       std::shared_ptr<X3DNode> node) {
  defs[name] = node;
  return node;
}

std::shared_ptr<X3DNode> Scene::resolve(const std::string &defName) const {
  auto it = defs.find(defName);
  return it == defs.end() ? nullptr : it->second;
}

std::shared_ptr<ProtoDeclaration> Scene::findProto(const std::string &name) const {
  for (const auto &p : protoDeclarations) {
    if (p && p->name == name) {
      return p;
    }
  }
  return nullptr;
}

void Scene::declareProto(std::shared_ptr<ProtoDeclaration> decl) {
  if (!decl) return;
  const std::string name = decl->name;
  std::erase_if(protoDeclarations, [&](const auto &p) {
    return p && p->name == name;
  });
  std::erase_if(externProtoDeclarations, [&](const auto &p) {
    return p && p->name == name;
  });
  protoDeclarations.push_back(std::move(decl));
}

void Scene::declareExternProto(std::shared_ptr<ExternProtoDeclaration> decl) {
  if (!decl) return;
  const std::string name = decl->name;
  std::erase_if(protoDeclarations, [&](const auto &p) {
    return p && p->name == name;
  });
  std::erase_if(externProtoDeclarations, [&](const auto &p) {
    return p && p->name == name;
  });
  externProtoDeclarations.push_back(std::move(decl));
}

void Scene::resolveRoutes() {
  for (auto &r : routes) {
    // Direct API-authored endpoints are already bound. An expired weak
    // endpoint stays expired and is safely omitted by the runtime bridge;
    // never resurrect it through a coincidentally reused DEF name.
    if (r.binding == Route::Binding::DirectNodes)
      continue;
    r.from = resolve(r.fromNode);
    r.to = resolve(r.toNode);
  }
}

const MFNode *inlineRoots(const Scene::InlineScenes &scenes, const X3DNode &node) {
  if (scenes.empty()) return nullptr;
  const auto it = scenes.find(&node);
  return it != scenes.end() && it->second && node.nodeTypeName() == "Inline"
      ? &it->second->rootNodes : nullptr;
}

bool hasChildScope(const X3DNode &node) {
  return node.nodeTypeName() == "Inline" || findField(node, "children") != nullptr;
}

} // namespace x3d::runtime
