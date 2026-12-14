#include "address.hpp"

namespace x3d::x3drc {

namespace {

bool reserved(char c) {
  return c == ':' || c == '$' || c == '/' || c == '%' || c == '#' || c == '[' || c == ']';
}

} // namespace

bool isHandle(std::string_view h) {
  if (h.empty() || h.size() > 64) return false;
  for (char c : h)
    if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' ||
          c == '-'))
      return false;
  return true;
}

std::optional<Address> parseAddress(std::string_view text, std::string &error) {
  Address a;
  std::string_view node = text;
  if (const auto hash = text.find('#'); hash != std::string_view::npos) {
    a.field = std::string(text.substr(hash + 1));
    a.hasField = true;
    node = text.substr(0, hash);
    if (a.field.empty()) {
      error = "empty field name";
      return std::nullopt;
    }
    for (char c : a.field)
      if (reserved(c) || c == ' ') {
        error = "invalid field name";
        return std::nullopt;
      }
  }
  if (node.empty()) {
    error = "empty address";
    return std::nullopt;
  }
  if (node[0] == '$') {
    a.handle = std::string(node.substr(1));
    if (!isHandle(a.handle)) {
      error = "invalid handle";
      return std::nullopt;
    }
    return a;
  }
  auto path = runtime::parseNodePath(node, error);
  if (!path) return std::nullopt;
  a.path = std::move(*path);
  return a;
}

} // namespace x3d::x3drc
