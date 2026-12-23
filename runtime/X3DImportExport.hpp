// X3DImportExport.hpp
// Hand-written runtime model for the X3D <IMPORT> and <EXPORT> statements.
#ifndef X3D_RUNTIME_IMPORT_EXPORT_HPP
#define X3D_RUNTIME_IMPORT_EXPORT_HPP

#include <cstdint>
#include <string>

namespace x3d::runtime {

/**
 * @brief An <IMPORT> statement: exposes a DEF from an Inline'd scene.
 * @details `<IMPORT inlineDEF='Inline1' importedDEF='Foo' AS='Bar'/>`.
 *          `as` is optional; when empty the imported name is used unchanged.
 */
struct Import {
  std::string inlineDEF;    // DEF of the Inline node whose scene is imported
  std::string importedDEF;  // DEF inside that scene to bring into this one
  std::string as;           // local alias (optional)
  bool aliasConflict = false; // retained for round trips, excluded from binding
  std::uint32_t sourceLine = 0; // line in the parsed file, 0 if unknown
  std::string description{}; // author's note (optional, X3D 4.1)

  const std::string &alias() const { return as.empty() ? importedDEF : as; }
};

/**
 * @brief An <EXPORT> statement: makes a local DEF visible to importing scenes.
 * @details `<EXPORT localDEF='Foo' AS='Bar'/>`. `as` is optional.
 */
struct Export {
  std::string localDEF;  // DEF in this scene to expose
  std::string as;        // exported alias (optional)
  bool aliasConflict = false;
  std::uint32_t sourceLine = 0;
  std::string description{}; // author's note (optional, X3D 4.1)

  const std::string &alias() const { return as.empty() ? localDEF : as; }
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_IMPORT_EXPORT_HPP
