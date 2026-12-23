// runtime/io/file/FileResolver.hpp
// Local-file AssetResolver backend (Networking level 1: file: protocol).
// Answers Ready when `url` resolves inside the confinement root
// (ADR-0038, x3d::codec::confineLocalIncludePath) and is readable; Failed
// otherwise. Never Pending: local I/O is synchronous.
#ifndef X3D_RUNTIME_IO_FILE_FILE_RESOLVER_HPP
#define X3D_RUNTIME_IO_FILE_FILE_RESOLVER_HPP

#include "AssetResolver.hpp"
#include "FilePath.hpp"
#include "PathConfine.hpp"
#include "X3DParse.hpp" // detail::activeConfineRoot()

#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

namespace x3d::runtime::io::file {

namespace detail {
inline extract::AssetResult readLocalAsset(const std::string &urlIn, const std::string &base,
                                           const std::string &root) {
  const std::string url = urlIn.substr(0, urlIn.find('#'));
  const auto confined = x3d::codec::confineLocalIncludePath(url, base, root);
  if (!confined) return extract::AssetResult::makeFailed();
  const auto file = utf8Path(*confined);
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec)) return extract::AssetResult::makeFailed();
  std::ifstream f(file, std::ios::binary);
  if (!f) return extract::AssetResult::makeFailed();
  return extract::AssetResult::makeReady(
      std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f), {}));
}
} // namespace detail

inline extract::AssetResolver makeFileResolver(std::string baseDir = "") {
  return [base = std::move(baseDir)](const std::string &url, extract::AssetKind) {
    return detail::readLocalAsset(url, base, x3d::codec::detail::activeConfineRoot());
  };
}

/// The same for urls already resolved against documents under `root`, as the
/// parse-time loaders (assetResolversFrom, assetResolversWithGltf) pass them.
inline extract::AssetResolver makeFileDocumentResolver(std::string root) {
  return [root = std::move(root)](const std::string &url, extract::AssetKind) {
    const auto relative = utf8Path(url).lexically_relative(utf8Path(root));
    if (relative.empty()) return extract::AssetResult::makeFailed();
    return detail::readLocalAsset(genericPathText(relative), root, root);
  };
}

/// Resolve each asset relative to its authoring document within a shared root.
inline extract::ResourceResolver makeFileResourceResolver(std::string confineRoot) {
  return [root = std::move(confineRoot)](const extract::ResourceRequest &request) {
    return detail::readLocalAsset(request.url, request.baseUrl.empty() ? root : request.baseUrl, root);
  };
}

} // namespace x3d::runtime::io::file

#endif // X3D_RUNTIME_IO_FILE_FILE_RESOLVER_HPP
