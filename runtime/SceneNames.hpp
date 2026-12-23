// SceneNames.hpp — the DEF, IMPORT and EXPORT name tables of a running Scene
// as script services read and change them (ISO/IEC 19775-2 6.4.7-6.4.12).
// Shared by the ECMAScript browser services and the X3DRC Java Script host.
#ifndef X3D_RUNTIME_SCENE_NAMES_HPP
#define X3D_RUNTIME_SCENE_NAMES_HPP

#include "X3DScene.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace x3d::runtime::scene_names {

enum class Status {
  Ok,
  NoSuchName,     ///< no DEF, export or import by that name
  NotLoadedInline, ///< the node is not a loaded Inline with a DEF name
  NotExported,    ///< the Inline's scene exports no node by that name
  NameConflict,   ///< the requested name is in use by a different kind of declaration
};

/// DEF names with a live node, sorted.
std::vector<std::string> named(const Scene &scene);
/// Exported names (the AS name, else the local DEF), sorted.
std::vector<std::string> exported(const Scene &scene);

/// The node exported as `name`, or null.
std::shared_ptr<x3d::nodes::X3DNode> exportedNode(const Scene &scene, const std::string &name);
/// The node the loaded Inline `inl` exports as `name`, or null.
std::shared_ptr<x3d::nodes::X3DNode> exportedByInline(const Scene &scene, const x3d::nodes::X3DNode *inl,
                                                      const std::string &name);
/// Whether a statement declares `name` as an import in this scope, even before load.
bool isImportAlias(const Scene &scene, std::string_view name);
/// The node imported as `alias` from a loaded Inline, or null (also while the
/// Inline is unloaded).
std::shared_ptr<x3d::nodes::X3DNode> importedNode(const Scene &scene, const std::string &alias);
/// The DEF name `node` has in `scene`, or empty.
std::string defNameOf(const Scene &scene, const x3d::nodes::X3DNode *node);

/// Name `node` `name`, replacing what the name held.
Status updateNamed(Scene &scene, const std::string &name, std::shared_ptr<x3d::nodes::X3DNode> node);
Status removeNamed(Scene &scene, const std::string &name);

/// Export the node DEF'd `localDEF` as `as`, replacing an export of that name.
Status updateExported(Scene &scene, const std::string &localDEF, const std::string &as);
Status removeExported(Scene &scene, const std::string &name);

/// Import the node `inl`'s scene exports as `exportedName`, under `alias`,
/// replacing an import of that alias. `inl` must be a loaded Inline with a DEF name.
Status updateImported(Scene &scene, const x3d::nodes::X3DNode *inl,
                      const std::string &exportedName, const std::string &alias);
Status removeImported(Scene &scene, const std::string &alias);

} // namespace x3d::runtime::scene_names

#endif // X3D_RUNTIME_SCENE_NAMES_HPP
