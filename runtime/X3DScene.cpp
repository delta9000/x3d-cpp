#include "X3DScene.hpp"

#include "x3d/nodes/X3DProgrammableShaderObject.hpp"

#include <algorithm>
#include <any>
#include <string_view>
#include <unordered_set>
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

const std::string &Scene::baseUrlOf(const std::weak_ptr<X3DNode> &node, const std::string &fallback) const {
  const auto own = nodeBaseUrls.find(node);
  return own == nodeBaseUrls.end() || !own->second.known() ? fallback : own->second.str();
}

void Scene::dropDeadNodeRecords() {
  constexpr std::size_t kMinRecords = 64;
  const auto records = [&] {
    return nodeBaseUrls.size() + deferredInlineResolvers.size() + refusedInlines.size() +
           unitFieldSources.size() + protoInitialValueProfiles.size();
  };
  if (records() < std::max(kMinRecords, nodeRecordsScanAt_)) return;
  const auto dead = [](const auto &entry) { return entry.first.expired(); };
  std::erase_if(nodeBaseUrls, dead);
  std::erase_if(deferredInlineResolvers, dead);
  std::erase_if(refusedInlines, dead);
  std::erase_if(unitFieldSources, dead);
  std::erase_if(protoInitialValueProfiles, dead);
  nodeRecordsScanAt_ = 2 * records();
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

void ProtoBody::recordChildNode(const std::shared_ptr<X3DNode> &parent,
                                const std::string &field,
                                const std::shared_ptr<X3DNode> &child) {
  nodeStatements[parent].push_back(
      {ProtoBodyStatement::Kind::Node, child, 0, {}, {}, field});
}

void ProtoBody::recordChildInstance(const std::shared_ptr<X3DNode> &parent,
                                    const std::string &field, std::size_t index) {
  nodeStatements[parent].push_back(
      {ProtoBodyStatement::Kind::Instance, {}, index, {}, {}, field});
}

void ProtoBody::recordChildProto(const std::shared_ptr<X3DNode> &parent,
                                 const std::shared_ptr<ProtoDeclaration> &decl) {
  nodeStatements[parent].push_back(
      {ProtoBodyStatement::Kind::Proto, {}, 0, decl, {}});
}

void ProtoBody::recordChildExternProto(
    const std::shared_ptr<X3DNode> &parent,
    const std::shared_ptr<ExternProtoDeclaration> &decl) {
  nodeStatements[parent].push_back(
      {ProtoBodyStatement::Kind::ExternProto, {}, 0, {}, decl});
}

void ProtoBody::recordNode(const std::shared_ptr<X3DNode> &node) {
  statements.push_back({ProtoBodyStatement::Kind::Node, node, 0, {}, {}});
}

void ProtoBody::recordInstance(std::size_t index) {
  statements.push_back({ProtoBodyStatement::Kind::Instance, {}, index, {}, {}});
}

void ProtoBody::recordProto(const std::shared_ptr<ProtoDeclaration> &decl) {
  statements.push_back({ProtoBodyStatement::Kind::Proto, {}, 0, decl, {}});
}

void ProtoBody::recordExternProto(const std::shared_ptr<ExternProtoDeclaration> &decl) {
  statements.push_back({ProtoBodyStatement::Kind::ExternProto, {}, 0, {}, decl});
}

std::vector<ProtoBodyStatement> ProtoBody::orderedStatements() const {
  std::vector<ProtoBodyStatement> result;
  std::unordered_map<const X3DNode *, std::size_t> availableNodes;
  std::unordered_map<const X3DNode *, std::size_t> consumedNodes;
  std::unordered_set<std::size_t> seenInstances;
  for (const auto &node : nodes)
    if (node) ++availableNodes[node.get()];
  for (const auto &entry : statements) {
    if (entry.kind == ProtoBodyStatement::Kind::Node) {
      if (!entry.node) continue;
      if (consumedNodes[entry.node.get()] >= availableNodes[entry.node.get()])
        continue;
      ++consumedNodes[entry.node.get()];
    }
    if (entry.kind == ProtoBodyStatement::Kind::Instance) {
      if (entry.instanceIndex >= nestedInstances.size() ||
          nestedInstances[entry.instanceIndex].parent.lock())
        continue;
      seenInstances.insert(entry.instanceIndex);
    }
    if (entry.kind == ProtoBodyStatement::Kind::Proto && !entry.proto)
      continue;
    if (entry.kind == ProtoBodyStatement::Kind::ExternProto && !entry.externProto)
      continue;
    result.push_back(entry);
  }
  for (const auto &node : nodes) {
    if (!node) continue;
    if (consumedNodes[node.get()] > 0) {
      --consumedNodes[node.get()];
      continue;
    }
    result.push_back({ProtoBodyStatement::Kind::Node, node, 0, {}, {}});
  }
  for (std::size_t i = 0; i < nestedInstances.size(); ++i)
    if (!nestedInstances[i].parent.lock() && !seenInstances.contains(i))
      result.push_back({ProtoBodyStatement::Kind::Instance, {}, i, {}, {}});
  return result;
}

void forEachShaderFieldNode(const DynamicFieldStore &store, const X3DNode &node,
                            const std::function<void(const std::shared_ptr<X3DNode> &)> &visit) {
  if (!dynamic_cast<const x3d::nodes::X3DProgrammableShaderObject *>(&node)) return;
  const auto fields = store.authorFieldList(node);
  for (const FieldInfo &field : *fields) {
    if (!field.get || !field.isNode() || reportsOnly(field)) continue;
    const std::any value = field.get(node);
    if (const auto *one = std::any_cast<std::shared_ptr<X3DNode>>(&value)) {
      if (*one) visit(*one);
    } else if (const auto *list = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(&value)) {
      for (const auto &child : *list)
        if (child) visit(child);
    }
  }
}

} // namespace x3d::runtime
