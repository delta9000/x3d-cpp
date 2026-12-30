// Policy files: tokens, the exposed surface and the browser checks.
#include "x3drc/server.hpp"

#include "json.hpp"

#include <FilePath.hpp>

#include <algorithm>
#include <fstream>
#include <sstream>
#include <stdexcept>

namespace x3d::x3drc {

const char *roleName(Role role) {
  switch (role) {
  case Role::Observer: return "observer";
  case Role::Operator: return "operator";
  case Role::Editor: return "editor";
  case Role::Admin: return "admin";
  }
  return "observer";
}

std::optional<Role> roleFromName(std::string_view name) {
  for (Role r : {Role::Observer, Role::Operator, Role::Editor, Role::Admin})
    if (name == roleName(r)) return r;
  return std::nullopt;
}

namespace {

[[noreturn]] void bad(const std::string &why) { throw std::runtime_error("policy: " + why); }

Role role(const JsonValue &v, const std::string &where) {
  if (!v.isString()) bad(where + " must be a role name");
  auto r = roleFromName(v.str());
  if (!r) bad(where + ": unknown role '" + std::string(v.str()) + "'");
  return *r;
}

std::vector<std::string> strings(const JsonValue &v, const std::string &where) {
  if (!v.isArray()) bad(where + " must be an array of strings");
  std::vector<std::string> out;
  for (const auto &e : v.array()) {
    if (!e.isString()) bad(where + " must be an array of strings");
    out.push_back(std::string(e.str()));
  }
  return out;
}

ExposeRule rule(const JsonValue &v, std::size_t index) {
  const std::string where = "expose[" + std::to_string(index) + "]";
  if (!v.isObject()) bad(where + " must be an object");
  ExposeRule r;
  for (const auto &[key, value] : v.object()) {
    if (key == "at") {
      if (!value.isString()) bad(where + ".at must be a string");
      r.at = value.str();
    } else if (key == "type") {
      if (!value.isString()) bad(where + ".type must be a string");
      r.type = value.str();
    } else if (key == "fields") {
      r.fields = strings(value, where + ".fields");
    } else if (key == "ranges") {
      if (!value.isObject()) bad(where + ".ranges must be an object");
      for (const auto &[field, range] : value.object()) {
        if (!range.isArray() || range.array().size() != 2 || !range.array()[0].isNumber() ||
            !range.array()[1].isNumber() || range.array()[0].number > range.array()[1].number)
          bad(where + ".ranges." + std::string(field) + " must be [min, max]");
        r.ranges[std::string(field)] = {range.array()[0].number, range.array()[1].number};
      }
    } else if (key == "labels") {
      if (!value.isObject()) bad(where + ".labels must be an object");
      for (const auto &[field, label] : value.object()) {
        if (!label.isString()) bad(where + ".labels." + std::string(field) + " must be a string");
        r.labels[std::string(field)] = std::string(label.str());
      }
    } else {
      bad(where + ": unknown member '" + std::string(key) + "'");
    }
  }
  if (r.at.empty() == r.type.empty()) bad(where + " needs exactly one of at and type");
  if (r.fields.empty()) bad(where + ".fields must name at least one field or \"*\"");
  return r;
}

} // namespace

std::optional<Role> Policy::roleOf(std::string_view token) const {
  std::optional<Role> found;
  if (token.empty()) return found;
  for (const auto &[known, role] : tokens) {
    // Compare every byte of the longer string, whatever matched so far.
    const std::size_t n = std::max(known.size(), token.size());
    unsigned char diff = known.size() == token.size() ? 0 : 1;
    for (std::size_t i = 0; i < n; ++i) {
      const unsigned char a = i < known.size() ? static_cast<unsigned char>(known[i]) : 0;
      const unsigned char b = i < token.size() ? static_cast<unsigned char>(token[i]) : 0;
      diff |= static_cast<unsigned char>(a ^ b);
    }
    if (diff == 0) found = role;
  }
  return found;
}

Policy Policy::parse(const std::string &text) {
  x3d::json::Document root;
  try {
    root = x3d::json::parseComplete(text);
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const std::exception &e) {
    bad(e.what());
  }
  if (!root->isObject()) bad("the file must hold a JSON object");
  Policy p;
  for (const auto &[key, value] : root->object()) {
    if (key == "tokens") {
      if (!value.isObject()) bad("tokens must map token strings to roles");
      // Errors name a token by its position: the file is secret, the log may not be.
      std::size_t index = 0;
      for (const auto &[token, r] : value.object()) {
        const std::string where = "tokens[" + std::to_string(index++) + "]";
        if (token.empty()) bad("an empty token at " + where);
        p.tokens[std::string(token)] = role(r, where);
      }
    } else if (key == "stdio") {
      p.stdioRole = role(value, "stdio");
    } else if (key == "expose") {
      if (!value.isArray()) bad("expose must be an array");
      for (std::size_t i = 0; i < value.array().size(); ++i) p.expose.push_back(rule(value.array()[i], i));
    } else if (key == "origins") {
      p.origins = strings(value, "origins");
    } else if (key == "hosts") {
      p.hosts = strings(value, "hosts");
    } else if (key == "structure") {
      p.structure = role(value, "structure");
      if (*p.structure < Role::Editor) bad("structure must be \"editor\" or \"admin\"");
    } else if (key == "picture") {
      p.picture = role(value, "picture");
    } else if (key == "pointer") {
      p.pointer = role(value, "pointer");
      if (p.pointer < Role::Operator) bad("pointer must be \"operator\", \"editor\" or \"admin\"");
    } else if (key == "urls") {
      p.urls = strings(value, "urls");
      for (std::size_t i = 0; i < p.urls.size(); ++i) {
        const auto &prefix = p.urls[i];
        const auto address = prefix.find("://");
        if (prefix != "data:" && (address == std::string::npos || address == 0 || !prefix.ends_with('/') ||
                                  prefix.size() < address + 4))
          bad("urls[" + std::to_string(i) + "] must be \"data:\" or a url that ends with /");
      }
    } else {
      bad("unknown member '" + std::string(key) + "'");
    }
  }
  return p;
}

Policy Policy::load(const std::string &path) {
  std::ifstream in(x3d::runtime::utf8Path(path), std::ios::binary);
  if (!in) bad("cannot open " + path);
  std::ostringstream text;
  text << in.rdbuf();
  try {
    return parse(text.str());
  } catch (const std::bad_alloc &) {
    throw;
  } catch (const std::exception &e) {
    throw std::runtime_error(path + ": " + e.what());
  }
}

} // namespace x3d::x3drc
