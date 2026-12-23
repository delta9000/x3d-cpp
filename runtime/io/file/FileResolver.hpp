// runtime/io/file/FileResolver.hpp
// Local-file AssetResolver backend (Networking level 1: file: protocol).
// Answers Ready when `url` resolves inside the confinement root
// (ADR-0038, x3d::codec::confineLocalFile) and is a readable regular
// file of at most `maxBytes`; Failed otherwise. Never Pending: local I/O is synchronous.
#ifndef X3D_RUNTIME_IO_FILE_FILE_RESOLVER_HPP
#define X3D_RUNTIME_IO_FILE_FILE_RESOLVER_HPP

#include "AssetResolver.hpp"
#include "FilePath.hpp"
#include "PathConfine.hpp"
#include "../ReadFile.hpp"
#include "X3DParse.hpp" // detail::activeConfineRoot()

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace x3d::runtime::io::file {

/// Largest file these resolvers read by default, as HttpResolverOptions::maxBytes.
inline constexpr std::uint64_t kMaxFileBytes = 256ull * 1024 * 1024;

namespace detail {
inline extract::AssetResult readLocalAsset(const std::string &urlIn, const std::string &base,
                                           const std::string &root,
                                           std::uint64_t maxBytes = kMaxFileBytes) {
  const auto file = x3d::codec::confineLocalFile(urlIn.substr(0, urlIn.find('#')), base, root);
  const auto limit = static_cast<std::size_t>(
      std::min<std::uint64_t>(maxBytes, std::numeric_limits<std::size_t>::max()));
  std::vector<std::uint8_t> bytes;
  if (!file || !io::detail::readFile(*file, bytes, limit)) return extract::AssetResult::makeFailed();
  return extract::AssetResult::makeReady(std::move(bytes));
}
} // namespace detail

inline extract::AssetResolver makeFileResolver(std::string baseDir = "",
                                               std::uint64_t maxBytes = kMaxFileBytes) {
  return [base = std::move(baseDir), maxBytes](const std::string &url, extract::AssetKind) {
    return detail::readLocalAsset(url, base, x3d::codec::detail::activeConfineRoot(), maxBytes);
  };
}

/// The same for urls already resolved against documents under `root`, as the
/// parse-time loaders (assetResolversFrom, assetResolversWithGltf) pass them.
inline extract::AssetResolver makeFileDocumentResolver(std::string root,
                                                       std::uint64_t maxBytes = kMaxFileBytes) {
  return [root = std::move(root), maxBytes](const std::string &url, extract::AssetKind) {
    const auto relative = utf8Path(url).lexically_relative(utf8Path(root));
    if (relative.empty()) return extract::AssetResult::makeFailed();
    return detail::readLocalAsset(genericPathText(relative), root, root, maxBytes);
  };
}

/// Resolve each asset relative to its authoring document within a shared root.
inline extract::ResourceResolver makeFileResourceResolver(std::string confineRoot,
                                                          std::uint64_t maxBytes = kMaxFileBytes) {
  return [root = std::move(confineRoot), maxBytes](const extract::ResourceRequest &request) {
    return detail::readLocalAsset(request.url, request.baseUrl.empty() ? root : request.baseUrl, root,
                                  maxBytes);
  };
}

} // namespace x3d::runtime::io::file

#endif // X3D_RUNTIME_IO_FILE_FILE_RESOLVER_HPP
