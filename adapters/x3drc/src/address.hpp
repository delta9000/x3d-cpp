// X3DRC addresses: `[context '::'] node ['#' field]`, where a node is a DEF or
// IMPORT AS name, `$handle` or `/roots/n(/field/n)*`, and a context names an
// Inline by DEF. Names write ':' '$' '/' '%' '#' '[' ']' as %XX.
#ifndef X3DRC_ADDRESS_HPP
#define X3DRC_ADDRESS_HPP

#include "NodePath.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace x3d::x3drc {

struct Address {
  std::string handle;     ///< set for `$handle`; then `path` is unused
  runtime::NodePath path; ///< contexts plus a name, or a root position
  std::string field;      ///< empty when the address names a node only
  bool hasField = false;
};

/// Parse `text`; on failure return nothing and set `error`.
std::optional<Address> parseAddress(std::string_view text, std::string &error);

/// `name` with the reserved characters written as %XX.
std::string escapeName(std::string_view name);

/// The text form of `path` (no field).
std::string formatPath(const runtime::NodePath &path);

/// Whether `handle` is 1 to 64 characters from A-Z a-z 0-9 _ -.
bool isHandle(std::string_view handle);

} // namespace x3d::x3drc

#endif // X3DRC_ADDRESS_HPP
