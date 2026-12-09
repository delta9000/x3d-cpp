#include "SceneNames.hpp"

#include "InlineExpand.hpp"

#include <algorithm>

namespace x3d::runtime::scene_names {
namespace {

std::string exportName(const Export &e) { return e.as.empty() ? e.localDEF : e.as; }
std::string importAlias(const Import &i) { return i.as.empty() ? i.importedDEF : i.as; }

} // namespace

std::vector<std::string> named(const Scene &scene) {
  std::vector<std::string> names;
  for (const auto &[name, node] : scene.defs)
    if (node) names.push_back(name);
  std::sort(names.begin(), names.end());
  return names;
}

std::vector<std::string> exported(const Scene &scene) {
  std::vector<std::string> names;
  for (const auto &e : scene.exports)
    if (!isImportAlias(scene, e.localDEF)) names.push_back(exportName(e));
  std::sort(names.begin(), names.end());
  return names;
}

std::shared_ptr<x3d::nodes::X3DNode> exportedNode(const Scene &scene, const std::string &name) {
  for (const auto &e : scene.exports)
    if (exportName(e) == name && !e.localDEF.empty() && !isImportAlias(scene, e.localDEF))
      if (const auto it = scene.defs.find(e.localDEF); it != scene.defs.end()) return it->second;
  return nullptr;
}

bool isImportAlias(const Scene &scene, std::string_view name) {
  return std::ranges::any_of(scene.imports, [&](const Import &i) {
    return (i.as.empty() ? i.importedDEF : i.as) == name;
  });
}

std::shared_ptr<x3d::nodes::X3DNode> importedNode(const Scene &scene, const std::string &alias) {
  // wireInlineImports puts each imported node in defs under its alias.
  if (!isImportAlias(scene, alias)) return nullptr;
  const auto it = scene.defs.find(alias);
  return it == scene.defs.end() ? nullptr : it->second;
}

std::string defNameOf(const Scene &scene, const x3d::nodes::X3DNode *node) {
  if (!node) return {};
  std::string found;
  for (const auto &[name, n] : scene.defs)
    if (n.get() == node && (found.empty() || name < found)) found = name;
  return found;
}

void updateNamed(Scene &scene, const std::string &name, std::shared_ptr<x3d::nodes::X3DNode> node) {
  scene.defs[name] = std::move(node);
}

Status removeNamed(Scene &scene, const std::string &name) {
  return scene.defs.erase(name) ? Status::Ok : Status::NoSuchName;
}

Status updateExported(Scene &scene, const std::string &localDEF, const std::string &as) {
  if (!scene.defs.contains(localDEF) || isImportAlias(scene, localDEF)) return Status::NoSuchName;
  std::erase_if(scene.exports, [&](const Export &e) { return exportName(e) == as; });
  scene.exports.push_back({localDEF, as == localDEF ? std::string() : as});
  return Status::Ok;
}

Status removeExported(Scene &scene, const std::string &name) {
  return std::erase_if(scene.exports, [&](const Export &e) { return exportName(e) == name; })
             ? Status::Ok
             : Status::NoSuchName;
}

Status updateImported(Scene &scene, const x3d::nodes::X3DNode *inl,
                      const std::string &exportedName, const std::string &alias) {
  const auto child = inl ? scene.expandedInlineScenes.find(inl) : scene.expandedInlineScenes.end();
  const std::string inlineDEF = defNameOf(scene, inl);
  if (child == scene.expandedInlineScenes.end() || !child->second || inlineDEF.empty())
    return Status::NotLoadedInline;
  if (!exportedNode(*child->second, exportedName)) return Status::NotExported;
  std::erase_if(scene.imports, [&](const Import &i) { return importAlias(i) == alias; });
  scene.imports.push_back({inlineDEF, exportedName, alias == exportedName ? std::string() : alias});
  wireInlineImports(scene);
  return Status::Ok;
}

Status removeImported(Scene &scene, const std::string &alias) {
  if (!std::erase_if(scene.imports, [&](const Import &i) { return importAlias(i) == alias; }))
    return Status::NoSuchName;
  scene.defs.erase(alias);
  return Status::Ok;
}

} // namespace x3d::runtime::scene_names
