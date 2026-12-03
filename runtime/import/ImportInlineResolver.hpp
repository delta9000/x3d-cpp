// ImportInlineResolver.hpp — an Inline loader that also reads mesh files, so
// an X3D 4.1 InlineGeometry (or an Inline) can name a glTF, OBJ, STL, PLY, USD
// ... file directly.
//
//   auto doc = x3d::codec::parseFile(path, "", {}, x3d::codec::localFileProtoResolver,
//                                    importer::meshInlineResolver());
//
// Header-only: it joins the parser and the import library, so a program that
// uses it links both (x3d_cpp::sdk does). Local files only, confined like the
// parser's own local loader (ADR-0038).
#ifndef X3D_RUNTIME_IMPORT_IMPORT_INLINE_RESOLVER_HPP
#define X3D_RUNTIME_IMPORT_IMPORT_INLINE_RESOLVER_HPP

#include "AssetImport.hpp"
#include "InlineResolver.hpp"
#include "PathConfine.hpp"
#include "RecursionLimits.hpp"
#include "X3DParse.hpp"

#include <algorithm>
#include <exception>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace x3d::runtime::importer {

namespace inline_import_detail {

struct MeshInlineLoader {
  std::shared_ptr<const BackendRegistry> registry;

  std::shared_ptr<Scene> operator()(const std::vector<std::string> &urls,
                                    const std::string &baseUrl) const {
    // Files being loaded up the stack: a document that names itself, directly
    // or through others, is skipped (ISO/IEC 19775-1 §9.4.2).
    static thread_local std::vector<std::string> active;
    for (const std::string &raw : urls) {
      const std::string url = raw.substr(0, raw.find('#'));
      if (url.empty() || url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0 ||
          url.rfind("urn:", 0) == 0 || url.rfind("data:", 0) == 0)
        continue;
      const auto path = x3d::codec::confineLocalIncludePath(
          url, baseUrl, x3d::codec::detail::activeConfineRoot());
      if (!path || std::find(active.begin(), active.end(), *path) != active.end()) continue;
      active.push_back(*path);
      struct Pop {
        ~Pop() { active.pop_back(); }
      } pop;
      try {
        if (registry->select(*path)) {
          ImportOptions options;
          options.textures = false; // the content is used in place, not written out
          ImportResult result = importFile(*path, options, *registry);
          return std::make_shared<Scene>(std::move(result.document.scene));
        }
        auto doc = x3d::codec::parseFile(*path, "", {}, x3d::codec::localFileProtoResolver,
                                         InlineResolver(*this));
        return std::make_shared<Scene>(std::move(doc.scene));
      } catch (const ::x3d::ParseResourceLimitError &) {
        throw;
      } catch (const std::exception &) {
        // lenient: try the next candidate
      }
    }
    return nullptr;
  }
};

} // namespace inline_import_detail

/// An InlineResolver for local files: a url a backend in `registry` claims is
/// imported (without textures) as a scene; any other url is parsed as an X3D
/// document whose own Inline and InlineGeometry urls load the same way.
/// Fragments are left to the caller (InlineGeometry selects its node by one).
inline InlineResolver meshInlineResolver(BackendRegistry registry = builtinBackends()) {
  return inline_import_detail::MeshInlineLoader{
      std::make_shared<const BackendRegistry>(std::move(registry))};
}

} // namespace x3d::runtime::importer

#endif // X3D_RUNTIME_IMPORT_IMPORT_INLINE_RESOLVER_HPP
