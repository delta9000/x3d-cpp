#include "NodePath.hpp"

#include <charconv>
#include <vector>

namespace x3d::runtime {

namespace {

bool reserved(char c) {
  return c == ':' || c == '$' || c == '/' || c == '%' || c == '#' || c == '[' || c == ']';
}

int hexDigit(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

std::optional<std::string> unescape(std::string_view s, std::string &error) {
  if (s.empty()) {
    error = "empty name";
    return std::nullopt;
  }
  std::string out;
  for (std::size_t i = 0; i < s.size(); ++i) {
    const char c = s[i];
    if (c == '%') {
      if (i + 2 >= s.size()) {
        error = "truncated %XX escape";
        return std::nullopt;
      }
      const int hi = hexDigit(s[i + 1]);
      const int lo = hexDigit(s[i + 2]);
      if (hi < 0 || lo < 0) {
        error = "invalid %XX escape";
        return std::nullopt;
      }
      out += static_cast<char>(hi * 16 + lo);
      i += 2;
    } else if (reserved(c)) {
      error = std::string("'") + c + "' must be written as %XX in a name";
      return std::nullopt;
    } else {
      out += c;
    }
  }
  return out;
}

std::optional<std::size_t> index(std::string_view s) {
  if (s.empty() || (s.size() > 1 && s[0] == '0')) return std::nullopt;
  std::size_t v = 0;
  auto r = std::from_chars(s.data(), s.data() + s.size(), v);
  if (r.ec != std::errc{} || r.ptr != s.data() + s.size()) return std::nullopt;
  return v;
}

std::vector<std::string_view> split(std::string_view s, std::string_view sep) {
  std::vector<std::string_view> out;
  std::size_t start = 0;
  while (true) {
    const auto at = s.find(sep, start);
    if (at == std::string_view::npos) {
      out.push_back(s.substr(start));
      return out;
    }
    out.push_back(s.substr(start, at - start));
    start = at + sep.size();
  }
}

} // namespace

std::string escapeNodePathName(std::string_view name) {
  static const char *hex = "0123456789ABCDEF";
  std::string out;
  for (char c : name) {
    if (reserved(c)) {
      out += '%';
      out += hex[static_cast<unsigned char>(c) >> 4];
      out += hex[static_cast<unsigned char>(c) & 15];
    } else {
      out += c;
    }
  }
  return out;
}

std::string formatNodePath(const NodePath &path) {
  std::string out;
  for (const auto &c : path.contexts) out += escapeNodePathName(c) + "::";
  if (!path.name.empty()) return out + escapeNodePathName(path.name);
  out += "/roots/" + std::to_string(path.root);
  for (const auto &s : path.steps) out += "/" + s.field + "/" + std::to_string(s.index);
  return out;
}

std::optional<NodePath> parseNodePath(std::string_view text, std::string &error) {
  NodePath path;
  if (text.empty()) {
    error = "empty path";
    return std::nullopt;
  }
  // A root path may follow contexts: Rig::/roots/0. Split it off first.
  std::string_view contexts, last = text;
  if (const auto colons = text.rfind("::"); colons != std::string_view::npos) {
    contexts = text.substr(0, colons);
    last = text.substr(colons + 2);
  }
  if (!contexts.empty()) {
    for (auto part : split(contexts, "::")) {
      auto name = unescape(part, error);
      if (!name) return std::nullopt;
      path.contexts.push_back(std::move(*name));
    }
  } else if (text.size() >= 2 && text.substr(0, 2) == "::") {
    error = "empty context name";
    return std::nullopt;
  }
  if (!last.empty() && last[0] == '/') {
    auto parts = split(last.substr(1), "/");
    if (parts.size() < 2 || parts[0] != "roots" || parts.size() % 2 != 0) {
      error = "a root path is /roots/n(/field/n)*";
      return std::nullopt;
    }
    auto root = index(parts[1]);
    if (!root) {
      error = "invalid root index";
      return std::nullopt;
    }
    path.root = *root;
    for (std::size_t i = 2; i < parts.size(); i += 2) {
      auto at = index(parts[i + 1]);
      if (parts[i].empty() || !at) {
        error = "invalid root path step";
        return std::nullopt;
      }
      path.steps.push_back(NodePathStep{std::string(parts[i]), *at});
    }
    return path;
  }
  auto name = unescape(last, error);
  if (!name) return std::nullopt;
  path.name = std::move(*name);
  return path;
}

} // namespace x3d::runtime
