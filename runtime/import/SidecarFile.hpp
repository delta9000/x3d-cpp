// SidecarFile.hpp — which files a mesh file may open besides itself.
//
// OBJ material libraries, USD references and textures name other files. The
// name comes from the mesh, so it is confined like an Inline url (ADR-0038).
#ifndef X3D_RUNTIME_IMPORT_SIDECARFILE_HPP
#define X3D_RUNTIME_IMPORT_SIDECARFILE_HPP

#include "FilePath.hpp"
#include "X3DParse.hpp" // detail::activeConfineRoot()

#include <filesystem>
#include <optional>
#include <string>
#include <system_error>

namespace x3d::runtime::importer {

/// The tree a model's sidecar files must be in: the document's root while a
/// scene is being parsed, otherwise the model's directory.
inline std::string sidecarRoot(const std::string &modelPath) {
  const std::string &active = x3d::codec::detail::activeConfineRoot();
  if (!active.empty()) return active;
  const std::string dir = pathText(utf8Path(modelPath).parent_path());
  return dir.empty() ? "." : dir;
}

/// The canonical path of `file` when it is a regular file inside `root` after
/// `..` and symbolic links, as UTF-8.
inline std::optional<std::string> sidecarFile(const std::filesystem::path &file, const std::string &root) {
  namespace fs = std::filesystem;
  std::error_code ec;
  const fs::path canonicalRoot = fs::canonical(utf8Path(root), ec);
  if (ec) return std::nullopt;
  const fs::path path = fs::canonical(file, ec);
  if (ec || !fs::is_regular_file(path, ec)) return std::nullopt;
  const fs::path rel = path.lexically_relative(canonicalRoot);
  if (rel.empty() || *rel.begin() == "..") return std::nullopt;
  return pathText(path);
}

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_SIDECARFILE_HPP
