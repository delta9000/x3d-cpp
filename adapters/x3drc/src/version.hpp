// Protocol versions in session.hello: "major.minor" text, and the newest one
// that both sides speak.
#ifndef X3DRC_VERSION_HPP
#define X3DRC_VERSION_HPP

#include "json.hpp"

#include <charconv>
#include <cstddef>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace x3d::x3drc {

using Version = std::pair<int, int>;

inline std::optional<Version> parseVersion(std::string_view s) {
  const auto dot = s.find('.');
  if (dot == std::string_view::npos) return std::nullopt;
  Version v;
  const char *const point = s.data() + dot, *const end = s.data() + s.size();
  const auto major = std::from_chars(s.data(), point, v.first);
  const auto minor = std::from_chars(point + 1, end, v.second);
  if (major.ec != std::errc{} || major.ptr != point || minor.ec != std::errc{} || minor.ptr != end)
    return std::nullopt;
  return v;
}

inline std::string versionText(const Version &v) {
  return std::to_string(v.first) + "." + std::to_string(v.second);
}

/// "0.1", or "0.1 to 0.2".
inline std::string versionRange(const Version &oldest, const Version &newest) {
  return versionText(oldest) + (oldest == newest ? std::string() : " to " + versionText(newest));
}

/// The newest of `ours` (oldest first) from `lo` to `hi`.
template <std::size_t N>
std::optional<Version> newestCommon(const Version (&ours)[N], const Version &lo, const Version &hi) {
  for (std::size_t i = N; i-- > 0;)
    if (lo <= ours[i] && ours[i] <= hi) return ours[i];
  return std::nullopt;
}

/// `ours` as the JSON array of a version_mismatch's `supported`.
template <std::size_t N> std::string versionList(const Version (&ours)[N]) {
  Arr list;
  for (const Version &v : ours) list.str(versionText(v));
  return list.done();
}

} // namespace x3d::x3drc

#endif // X3DRC_VERSION_HPP
