#include "SceneInfo.hpp"
#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "X3DDocument.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <cctype>
#include <optional>
#include <string_view>

namespace x3d::runtime::scene_info {

std::vector<std::pair<FieldAddress, FieldAddress>> routes(X3DExecutionContext &ctx) {
  std::vector<std::pair<FieldAddress, FieldAddress>> out;
  const auto publicEndpoint = [&](const FieldAddress &address, bool asSource)
      -> std::optional<FieldAddress> {
    if (!ctx.idOf(address.node)) return std::nullopt;
    if (!address.field.starts_with("@proto:")) return address;
    const auto separator = address.field.find(':', std::string_view("@proto:").size());
    if (separator == std::string::npos) return std::nullopt;
    const auto name = address.field.substr(separator + 1);
    const auto iface = ctx.protoInterfaceField(address.node, name, asSource);
    if (iface && std::ranges::find(iface->targets, address) != iface->targets.end())
      return FieldAddress{address.node, iface->name};
    return std::nullopt;
  };
  ctx.graph().forEachRoute([&](const FieldAddress &from, const FieldAddress &to) {
    auto source = publicEndpoint(from, true);
    auto sink = publicEndpoint(to, false);
    if (source && sink) out.emplace_back(std::move(*source), std::move(*sink));
  });
  return out;
}

FieldTable fields(const X3DExecutionContext &ctx, const Scene *scene, const X3DNode &node) {
  auto *key = const_cast<X3DNode *>(&node);
  const auto declaration = [key](const Scene &scope) -> const std::vector<ProtoField> * {
    const auto found = scope.expandedSources.find(key);
    if (found == scope.expandedSources.end()) return nullptr;
    const auto &instance = found->second;
    if (instance.externDeclaration) return &instance.externDeclaration->interface;
    return instance.declaration ? &instance.declaration->interface : nullptr;
  };
  const auto *interface = scene ? declaration(*scene) : nullptr;
  if (scene && !interface)
    for (const auto &[_, child] : scene->expandedInlineScenes)
      if (child && (interface = declaration(*child))) break;
  if (!interface) return effectiveFields(node, ctx.authorFields());

  FieldTable out;
  if (const auto *metadata = findField(node, "metadata")) out.push_back(*metadata);
  for (const auto &field : *interface) {
    if (field.name == "metadata") continue;
    FieldInfo descriptor{};
    descriptor.x3dName = field.name;
    descriptor.type = field.type;
    descriptor.access = field.access;
    out.push_back(std::move(descriptor));
  }
  return out;
}

std::vector<Profile> supportedProfiles() {
  return {Profile::Core,       Profile::Interchange, Profile::CADInterchange,
          Profile::Interactive, Profile::Immersive,  Profile::MedicalInterchange,
          Profile::Full};
}

std::string encodingOf(const std::string &url) {
  std::string u = url.substr(0, url.find('?'));
  std::transform(u.begin(), u.end(), u.begin(),
                 [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
  const auto ends = [&](const char *suffix) {
    const std::string s(suffix);
    return u.size() >= s.size() && u.compare(u.size() - s.size(), s.size(), s) == 0;
  };
  if (ends(".gz")) u.resize(u.size() - 3);
  if (ends(".x3d") || ends(".x3dz")) return "XML";
  if (ends(".x3dv") || ends(".x3dvz")) return "VRML";
  if (ends(".wrl") || ends(".wrz")) return "ASCII";
  if (ends(".x3db")) return "BINARY";
  if (ends(".json") || ends(".x3dj")) return "JSON";
  return "NONE";
}

void setMeta(X3DDocument &document, const std::string &name, const std::string &content) {
  auto &meta = document.head.meta;
  std::erase_if(meta, [&](const Meta &m) { return m.name == name; });
  Meta m;
  m.name = name;
  m.content = content;
  meta.push_back(std::move(m));
}

bool removeMeta(X3DDocument &document, const std::string &name) {
  return std::erase_if(document.head.meta, [&](const Meta &m) { return m.name == name; }) != 0;
}

} // namespace x3d::runtime::scene_info
