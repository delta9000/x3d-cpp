#ifndef X3D_WRITER_OPTIONS_HPP
#define X3D_WRITER_OPTIONS_HPP

#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace x3d::codec {

struct WriterOptions {
  // 1..17 significant digits. Unset uses shortest round-trip formatting.
  std::optional<int> significantDigits = std::nullopt;
  // Asked for each entry of a url list, inline Script source included; what it
  // returns is written instead. Covers url fields of nodes, PROTO defaults and
  // instances (UrlLists.hpp) and EXTERNPROTO urls, not those of unknown nodes.
  std::function<std::optional<std::string>(const std::string &url)> mapUrl = nullptr;
  // Told each of those lists that the document loads something from, before
  // mapUrl: all but the ones an Anchor opens.
  std::function<void(const std::vector<std::string> &urls)> seeResourceUrls = nullptr;
};

} // namespace x3d::codec

#endif // X3D_WRITER_OPTIONS_HPP
