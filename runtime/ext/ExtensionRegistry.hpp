// Native EXTERNPROTO registration for the opt-in x3d_cpp_ext target.
// Core (x3d_cpp, sdk.hpp) must never include this file.
#ifndef X3D_RUNTIME_EXT_EXTENSION_REGISTRY_HPP
#define X3D_RUNTIME_EXT_EXTENSION_REGISTRY_HPP

#include "AssetDocumentResolvers.hpp"
#include "FieldRead.hpp"
#include "X3DProto.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace x3d::runtime::ext {

/// A native EXTERNPROTO body and the reflected fields to expose through IS.
struct ExtensionNodeSpec {
  std::string urn;
  std::string name;
  // Returns a fresh node on every call, with a stable nodeTypeName distinct
  // from standard node types. The native type can differ from the PROTO name.
  std::function<std::shared_ptr<x3d::nodes::X3DNode>()> factory;
  // Absent selects all fields in reflection order; a list uses its own order.
  std::optional<std::vector<std::string>> fields = std::nullopt;
  std::optional<AccessType> access = std::nullopt;
};

/// Build a fresh declaration with its own native clone factory. The interface
/// defaults for exposed SFNode and MFNode fields are null and empty.
inline std::shared_ptr<ProtoDeclaration>
makeExtensionProto(const ExtensionNodeSpec &spec) {
  if (spec.name.empty() || !spec.factory)
    throw std::invalid_argument("Extension node requires a PROTO name and factory");
  auto factory = spec.factory;
  auto body = factory();
  if (!body)
    throw std::invalid_argument("Extension node factory returned null: " + spec.name);

  auto decl = std::make_shared<ProtoDeclaration>();
  decl->name = spec.name;
  decl->createNode = [factory = std::move(factory), type = body->nodeTypeName()](
                         const std::string &requestedType) {
    return requestedType == type ? factory() : nullptr;
  };
  decl->body.nodes.push_back(body);
  const auto expose = [&](const FieldInfo &info) {
    if (spec.access && info.access != *spec.access) return;
    if (info.x3dName == "metadata") return; // every prototype instance has it already
    ProtoField field;
    field.name = info.x3dName;
    field.type = info.type;
    field.access = info.access;
    if ((info.access == AccessType::InitializeOnly || info.access == AccessType::InputOutput)
        && !info.isNode() && info.get)
      field.value = info.get(*body);
    decl->interface.push_back(std::move(field));
    decl->body.isConnections.push_back({body, info.x3dName, info.x3dName});
  };
  if (spec.fields) {
    std::set<std::string> selected;
    for (const auto &name : *spec.fields) {
      const auto *info = findField(*body, name);
      if (!info)
        throw std::invalid_argument("Unknown extension field " + spec.name + "." + name);
      if (!selected.insert(name).second)
        throw std::invalid_argument("Duplicate extension field " + spec.name + "." + name);
      expose(*info);
    }
  } else {
    for (const auto &info : body->fields()) expose(info);
  }
  return decl;
}

class ExtensionRegistry {
public:
  /// Register by literal URN, including any version suffix. Duplicate or empty
  /// URNs throw std::invalid_argument.
  void add(ExtensionNodeSpec spec) {
    auto urn = std::move(spec.urn);
    add(urn, [spec = std::move(spec)] { return makeExtensionProto(spec); });
  }

private:
  using DeclarationFactory = std::function<std::shared_ptr<ProtoDeclaration>()>;
  std::unordered_map<std::string, DeclarationFactory> factories_;

  // Also supports the built-in RoomGroup's composed body.
  void add(const std::string &urn, DeclarationFactory factory) {
    if (urn.empty()) throw std::invalid_argument("Extension URN must be nonempty");
    if (!factories_.try_emplace(urn, std::move(factory)).second)
      throw std::invalid_argument("Duplicate extension URN: " + urn);
  }

  friend x3d::codec::ProtoDeclarationResolver
  install(const ExtensionRegistry &, x3d::codec::ProtoDeclarationResolver);
  friend x3d::codec::ProtoDeclarationResolver
  install(x3d::codec::ProtoDeclarationResolver);
};

/// Install a snapshot in one resolver. The first registered URL in the
/// caller's list wins; otherwise the base receives the original arguments.
inline x3d::codec::ProtoDeclarationResolver
install(const ExtensionRegistry &registry, x3d::codec::ProtoDeclarationResolver base) {
  std::unordered_map<std::string, std::shared_ptr<ProtoDeclaration>> declarations;
  for (const auto &[urn, factory] : registry.factories_)
    declarations.emplace(urn, factory());

  return [base = std::move(base), declarations = std::move(declarations)](
             const std::vector<std::string> &urls, const std::string &baseUrl)
             -> std::shared_ptr<ProtoDeclaration> {
    for (const auto &url : urls) {
      const auto found = declarations.find(url);
      if (found != declarations.end()) return found->second;
    }
    return base ? base(urls, baseUrl) : nullptr;
  };
}

/// Carry registrations into every document loaded by assetResolversFrom.
inline x3d::codec::ProtoResolverDecorator
decorateProtoResolver(ExtensionRegistry registry) {
  return [registry = std::move(registry)](x3d::codec::ProtoDeclarationResolver base) {
    return install(registry, std::move(base));
  };
}

} // namespace x3d::runtime::ext
#endif
