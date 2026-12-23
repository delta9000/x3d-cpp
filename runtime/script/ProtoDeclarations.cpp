#include "ProtoDeclarations.hpp"

#include "ParseLimits.hpp"
#include "X3DDocument.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <utility>

namespace x3d::runtime::proto_declarations {

std::vector<Declaration> of(const Scene &scene, bool external) {
  std::vector<Declaration> out;
  if (external) {
    for (const auto &d : scene.externProtoDeclarations)
      if (d) out.push_back({nullptr, d});
  } else {
    for (const auto &d : scene.protoDeclarations)
      if (d) out.push_back({d, nullptr});
  }
  return out;
}

void set(Scene &scene, bool external, const std::vector<Declaration> &declarations) {
  if (external) {
    scene.externProtoDeclarations.clear();
    for (const auto &d : declarations) scene.externProtoDeclarations.push_back(d.external);
  } else {
    scene.protoDeclarations.clear();
    for (const auto &d : declarations) scene.protoDeclarations.push_back(d.proto);
  }
}

void update(Scene &scene, const std::string &name, Declaration declaration) {
  const auto put = [&](auto &list, auto one) {
    if (one->name != name) {
      one = std::make_shared<typename decltype(one)::element_type>(*one);
      one->name = name;
    }
    const auto found = std::ranges::find_if(list, [&](const auto &d) { return d && d->name == name; });
    if (found == list.end()) list.push_back(std::move(one));
    else *found = std::move(one);
  };
  if (declaration.external) put(scene.externProtoDeclarations, std::move(declaration.external));
  else put(scene.protoDeclarations, std::move(declaration.proto));
}

bool remove(Scene &scene, bool external, const std::string &name) {
  const auto drop = [&](auto &list) {
    return std::erase_if(list, [&](const auto &d) { return d && d->name == name; }) > 0;
  };
  return external ? drop(scene.externProtoDeclarations) : drop(scene.protoDeclarations);
}

LoadState loadState(const Scene &scene, const X3DDocument *document, const ExternProtoDeclaration &declaration) {
  if (document && std::ranges::any_of(document->protoWarnings, [&](const ProtoWarning &w) {
        return w.kind == ProtoWarning::Kind::UnresolvedExtern && w.instanceName == declaration.name;
      }))
    return LoadState::Failed;
  if (std::ranges::any_of(declaration.url, [&](const std::string &u) {
        return std::ranges::find(scene.pendingExternProtos, u) != scene.pendingExternProtos.end();
      }))
    return LoadState::InProgress;
  const bool used = std::ranges::any_of(scene.protoInstances,
                                        [&](const ProtoInstance &i) { return i.name == declaration.name; });
  return used ? LoadState::Complete : LoadState::NotStarted;
}

Instance instantiate(const Scene &scene, const Declaration &declaration,
                     const ProtoDeclarationResolver &resolver, const std::string &baseUrl, const Budget &budget) {
  Instance out;
  out.scene = std::make_shared<Scene>();
  out.scene->sourceProfile = scene.sourceProfile;
  out.scene->sourceVersion = scene.sourceVersion;
  out.scene->sourceComponents = scene.sourceComponents;
  ProtoInstance instance;
  instance.name = declaration.name();
  instance.declaration = declaration.proto;
  instance.externDeclaration = declaration.external;
  out.scene->protoInstances.push_back(std::move(instance));

  auto limits = codec::LoadLimitsScope::current();
  limits.budget = budget;
  const parse_meter::MeterScope meter(codec::meterFor(limits));
  const ProtoDeclarationResolver declines = [](const std::vector<std::string> &, const std::string &) {
    return std::shared_ptr<ProtoDeclaration>();
  };
  std::vector<ProtoWarning> warnings;
  expandScene(*out.scene, resolver ? resolver : declines, baseUrl, warnings);
  // A body that waits for an EXTERNPROTO of its own has no complete instance.
  if (!out.scene->pendingExternProtos.empty()) {
    out.state = LoadState::InProgress;
    out.problem = "still loading " + out.scene->pendingExternProtos.front();
  } else if (!out.scene->rootNodes.empty() && out.scene->rootNodes.front()) {
    out.state = LoadState::Complete;
    out.node = out.scene->rootNodes.front();
  } else {
    out.problem = warnings.empty() ? "it makes no node" : warnings.front().detail;
  }
  return out;
}

} // namespace x3d::runtime::proto_declarations
