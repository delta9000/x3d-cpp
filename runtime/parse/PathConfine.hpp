// Canonicalize include paths before checking confinement and cycle identity.
// Relative paths and explicit local file URIs resolve only inside the configured
// root. The default root is the top-level file's directory.
// See docs/wiki/explanation/decisions/0038-local-resolver-path-confinement.md (ADR-0038).

#ifndef X3D_PATH_CONFINE_HPP
#define X3D_PATH_CONFINE_HPP

#include "../FilePath.hpp"
#include "../InlineResolver.hpp"

#include <algorithm>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace x3d::codec {

namespace path_detail {

inline char lowerAscii(char c) {
  return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
}

inline bool sameAscii(std::string_view actual, std::string_view lower) {
  return std::ranges::equal(actual, lower, [](char c, char expected) {
    return lowerAscii(c) == expected;
  });
}

inline int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  const auto lower = lowerAscii(c);
  if (lower >= 'a' && lower <= 'f') return lower - 'a' + 10;
  return -1;
}

/// Percent-decodes a URI path. None for a malformed escape, and for an encoded
/// separator or NUL, which would change what the path names.
inline std::optional<std::string> percentDecoded(std::string_view uri) {
  std::string decoded;
  decoded.reserve(uri.size());
  for (std::size_t i = 0; i < uri.size(); ++i) {
    char c = uri[i];
    if (c == '%') {
      if (uri.size() - i < 3) return std::nullopt;
      const int hi = hexDigit(uri[i + 1]), lo = hexDigit(uri[i + 2]);
      if (hi < 0 || lo < 0) return std::nullopt;
      c = static_cast<char>(16 * hi + lo);
      if (c == '/') return std::nullopt;
      i += 2;
    }
    if (c == '\0' || c == '\\') return std::nullopt;
    decoded.push_back(c);
  }
  return decoded;
}

inline std::optional<std::filesystem::path> fileUriPath(std::string_view uri) {
  uri = uri.substr(5);
  uri = uri.substr(0, uri.find_first_of("?#"));
  if (uri.starts_with("//")) {
    const auto path = uri.find('/', 2);
    if (path == std::string_view::npos) return std::nullopt;
    const auto authority = uri.substr(2, path - 2);
    if (!authority.empty() && !sameAscii(authority, "localhost")) return std::nullopt;
    uri.remove_prefix(path);
  }
  if (!uri.starts_with('/') || uri.starts_with("//")) return std::nullopt;

  auto name = percentDecoded(uri);
  if (!name) return std::nullopt;
  std::string decoded = std::move(*name);
#if defined(_WIN32)
  // A Windows drive letter follows the URI's leading slash.
  if (decoded.size() >= 3 && lowerAscii(decoded[1]) >= 'a' &&
      lowerAscii(decoded[1]) <= 'z' && decoded[2] == ':')
    decoded.erase(0, 1);
#endif
  try {
    std::filesystem::path path(std::u8string(decoded.begin(), decoded.end()));
    if (path.is_absolute()) return path;
  } catch (const std::system_error &) {
    // The native path encoding may reject percent-decoded bytes.
  }
  return std::nullopt;
}

} // namespace path_detail

// Resolve a relative path or a file URI inside the caller's confinement root.
// Names and the result are UTF-8.
inline std::optional<std::string>
confineLocalIncludePath(const std::string &url, const std::string &baseDir,
                        const std::string &confineRoot) try {
  namespace fs = std::filesystem;
  using runtime::utf8Path;
  std::error_code ec;

  if (url.empty()) return std::nullopt;
  const bool isFileUri = path_detail::sameAscii(std::string_view(url).substr(0, 5), "file:");
  auto requested = isFileUri ? path_detail::fileUriPath(url) : std::optional<fs::path>{utf8Path(url)};
  if (!requested || (!isFileUri && requested->is_absolute())) return std::nullopt;

  fs::path base = baseDir.empty() ? fs::current_path(ec) : utf8Path(baseDir);
  if (ec)
    return std::nullopt;
  // The confinement boundary; falls back to `base` when no explicit root is set
  // (a direct parseDocument with only a baseUrl → tight per-source confinement).
  fs::path root =
      confineRoot.empty() ? base : utf8Path(confineRoot);
  root = fs::weakly_canonical(root, ec);
  if (ec)
    return std::nullopt;

  // weakly_canonical resolves `.`/`..` and de-aliases spellings even when the
  // target file does not exist (it canonicalizes the existing prefix and
  // lexically-normalizes the rest). Resolve the url against the source dir.
  fs::path cand = fs::weakly_canonical(fs::weakly_canonical(base, ec) / *requested, ec);
  if (ec)
    return std::nullopt;

  // A relative url is a URI reference, so "my%20box.glb" names "my box.glb".
  // A file whose own name holds the escape comes first.
  if (!isFileUri && url.find('%') != std::string::npos && !fs::exists(cand, ec)) {
    if (const auto decoded = path_detail::percentDecoded(url)) {
      const std::u8string name(decoded->begin(), decoded->end());
      cand = fs::weakly_canonical(fs::weakly_canonical(base, ec) / fs::path(name), ec);
      if (ec) return std::nullopt;
    }
  }

  // Confine: `cand` must be `root` itself or strictly under it. lexically_relative
  // returns "" when unrelated, or a path whose first component is ".." on escape.
  fs::path rel = cand.lexically_relative(root);
  if (rel.empty() || *rel.begin() == "..")
    return std::nullopt;

  return runtime::genericPathText(cand);
} catch (const std::system_error &) {
  return std::nullopt; // a name this platform cannot spell
}

/// The same for a file to be read now: nullopt unless it is an existing regular
/// file. Opening a named pipe would block, and a device may never end.
inline std::optional<std::string> confineLocalFile(const std::string &url, const std::string &baseDir,
                                                   const std::string &confineRoot) {
  auto path = confineLocalIncludePath(url, baseDir, confineRoot);
  std::error_code ec;
  if (path && !std::filesystem::is_regular_file(runtime::utf8Path(*path), ec)) path.reset();
  return path;
}

/// Keep deferred Inline loads within the same tree as the original document.
/// URLs resolve relative to the Inline's own source directory.
runtime::InlineResolver makeLocalFileInlineResolver(std::string confineRoot);

} // namespace x3d::codec

#endif // X3D_PATH_CONFINE_HPP
