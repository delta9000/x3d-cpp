#include "SceneNames.hpp"

#include "InlineExpand.hpp"

#include <algorithm>

namespace x3d::runtime::scene_names {
namespace {

bool aliasesExport(const Scene &scene, std::string_view name) {
  return std::ranges::any_of(scene.exports, [&](const Export &entry) {
    return !entry.aliasConflict && !entry.as.empty() && entry.as != entry.localDEF && entry.as == name;
  });
}

bool canExport(const Scene &scene, const Export &entry) {
  return !entry.aliasConflict && !isImportAlias(scene, entry.localDEF) &&
         !isImportAlias(scene, entry.alias()) &&
         (entry.as.empty() || entry.as == entry.localDEF || !scene.defs.contains(entry.as));
}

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
    if (canExport(scene, e)) names.push_back(e.alias());
  std::sort(names.begin(), names.end());
  return names;
}

std::shared_ptr<x3d::nodes::X3DNode> exportedNode(const Scene &scene, const std::string &name) {
  for (const auto &e : scene.exports)
    if (e.alias() == name && !e.localDEF.empty() && canExport(scene, e))
      if (const auto it = scene.defs.find(e.localDEF); it != scene.defs.end()) return it->second;
  return nullptr;
}

std::shared_ptr<x3d::nodes::X3DNode> exportedByInline(const Scene &scene, const x3d::nodes::X3DNode *inl,
                                                      const std::string &name) {
  if (!inl) return nullptr;
  const auto child = scene.expandedInlineScenes.find(inl);
  return child == scene.expandedInlineScenes.end() || !child->second ? nullptr : exportedNode(*child->second, name);
}

bool isImportAlias(const Scene &scene, std::string_view name) {
  return std::ranges::any_of(scene.imports, [&](const Import &i) {
    return !i.aliasConflict && i.alias() == name;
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

Status updateNamed(Scene &scene, const std::string &name, std::shared_ptr<x3d::nodes::X3DNode> node) {
  if (isImportAlias(scene, name) || aliasesExport(scene, name)) return Status::NameConflict;
  scene.defs[name] = std::move(node);
  return Status::Ok;
}

Status removeNamed(Scene &scene, const std::string &name) {
  if (isImportAlias(scene, name)) return Status::NoSuchName;
  return scene.defs.erase(name) ? Status::Ok : Status::NoSuchName;
}

Status updateExported(Scene &scene, const std::string &localDEF, const std::string &as) {
  if (!scene.defs.contains(localDEF) || isImportAlias(scene, localDEF)) return Status::NoSuchName;
  const auto &alias = as.empty() ? localDEF : as;
  if (alias != localDEF && (scene.defs.contains(alias) || isImportAlias(scene, alias)))
    return Status::NameConflict;
  std::erase_if(scene.exports, [&](const Export &e) { return e.alias() == alias; });
  scene.exports.push_back({localDEF, alias == localDEF ? std::string() : alias});
  return Status::Ok;
}

Status removeExported(Scene &scene, const std::string &name) {
  return std::erase_if(scene.exports, [&](const Export &e) { return e.alias() == name; })
             ? Status::Ok
             : Status::NoSuchName;
}

Status updateImported(Scene &scene, const x3d::nodes::X3DNode *inl,
                      const std::string &exportedName, const std::string &alias) {
  const auto child = inl ? scene.expandedInlineScenes.find(inl) : scene.expandedInlineScenes.end();
  const std::string inlineDEF = defNameOf(scene, inl);
  if (child == scene.expandedInlineScenes.end() || !child->second || inlineDEF.empty())
    return Status::NotLoadedInline;
  auto target = exportedNode(*child->second, exportedName);
  if (!target) return Status::NotExported;
  if ((scene.defs.contains(alias) && !isImportAlias(scene, alias)) || aliasesExport(scene, alias))
    return Status::NameConflict;
  std::erase_if(scene.imports, [&](const Import &i) { return i.alias() == alias; });
  scene.imports.push_back({inlineDEF, exportedName, alias == exportedName ? std::string() : alias});
  scene.defs.insert_or_assign(alias, std::move(target));
  wireInlineImports(scene);
  return Status::Ok;
}

Status removeImported(Scene &scene, const std::string &alias) {
  if (!isImportAlias(scene, alias)) return Status::NoSuchName;
  std::erase_if(scene.imports, [&](const Import &i) { return i.alias() == alias; });
  scene.defs.erase(alias);
  return Status::Ok;
}

} // namespace x3d::runtime::scene_names
