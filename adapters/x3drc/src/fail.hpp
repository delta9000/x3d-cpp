// The error a request ends with: a JSON-RPC error object (docs/wiki/reference/x3drc.md#errors).
#ifndef X3DRC_FAIL_HPP
#define X3DRC_FAIL_HPP

#include "json.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace x3d::x3drc {

namespace code {
constexpr int ParseError = -32700, InvalidRequest = -32600, MethodNotFound = -32601,
              InvalidParams = -32602, Internal = -32603, NotInitialized = -32002,
              AuthFailed = -32010, VersionMismatch = -32011, Denied = -32012, NotFound = -32013,
              StaleHandle = -32014, InvalidValue = -32015, TypeMismatch = -32016, Access = -32017,
              IndexOutOfRange = -32018, ContainmentCycle = -32019, InvalidRoute = -32020, Cancelled = -32021,
              ResourceLimit = -32022, InvalidSceneText = -32023, Faulted = -32024,
              PlacementChanged = -32025, Occupied = -32026, Refused = -32027, NotClickable = -32028;
}

/// A request failure: a JSON-RPC error object. `kind` is empty for the
/// JSON-RPC envelope codes.
struct Fail {
  int code = code::Internal;
  std::string kind;
  std::string message;
  std::vector<std::pair<std::string, std::string>> data; ///< raw JSON members
  int closeCode = 0; ///< close the connection after the response

  Fail &with(std::string key, std::string rawJson) {
    for (auto &[k, v] : data)
      if (k == key) {
        v = std::move(rawJson);
        return *this;
      }
    data.emplace_back(std::move(key), std::move(rawJson));
    return *this;
  }
  bool has(std::string_view key) const {
    return std::any_of(data.begin(), data.end(), [&](const auto &d) { return d.first == key; });
  }
  std::string json() const {
    Obj e;
    e.num("code", code).str("message", message);
    if (!kind.empty() || !data.empty()) {
      Obj d;
      if (!kind.empty()) d.str("kind", kind);
      for (const auto &[k, v] : data) d.raw(k, v);
      e.raw("data", d.done());
    }
    return e.done();
  }
};

inline Fail rpc(int c, std::string message) { return Fail{c, {}, std::move(message), {}, 0}; }
inline Fail err(int c, const char *kind, std::string message) {
  return Fail{c, kind, std::move(message), {}, 0};
}
inline Fail invalidParams(std::string m) { return rpc(code::InvalidParams, std::move(m)); }
inline Fail denied(std::string m) { return err(code::Denied, "denied", std::move(m)); }
inline Fail notFound(std::string m) { return err(code::NotFound, "not_found", std::move(m)); }
inline Fail invalidValue(std::string m) { return err(code::InvalidValue, "invalid_value", std::move(m)); }
inline Fail accessError(std::string m) { return err(code::Access, "access", std::move(m)); }
inline Fail resourceLimit(const char *limit, std::string m) {
  return err(code::ResourceLimit, "resource_limit", std::move(m)).with("limit", quote(limit));
}

} // namespace x3d::x3drc

#endif // X3DRC_FAIL_HPP
