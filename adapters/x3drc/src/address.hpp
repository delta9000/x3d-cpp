// X3DRC addresses: `node ['#' field]`, where a node is `$handle` or the text
// form of a runtime::NodePath (runtime/NodePath.hpp: `[context '::']* name`
// or `/roots/n(/field/n)*`, names writing ':' '$' '/' '%' '#' '[' ']' as %XX).
// `$name::DEF` names a node of the text that a request inserts as `name`.
#ifndef X3DRC_ADDRESS_HPP
#define X3DRC_ADDRESS_HPP

#include "NodePath.hpp"

#include <optional>
#include <string>
#include <string_view>

namespace x3d::x3drc {

struct Address {
  std::string handle;     ///< set for `$handle`; then `path` is unused
  std::string inner;      ///< the DEF of `$handle::DEF`
  runtime::NodePath path; ///< contexts plus a name, or a root position
  std::string field;      ///< empty when the address names a node only
  bool hasField = false;
};

/// Parse `text`; on failure return nothing and set `error`. `$name::DEF` needs
/// `requestNames`.
std::optional<Address> parseAddress(std::string_view text, std::string &error, bool requestNames = false);

/// Whether `name` has the form of the handles that a server gives out, `n-4`.
bool serverHandle(std::string_view name);

/// Whether `handle` is 1 to 64 characters from A-Z a-z 0-9 _ -.
bool isHandle(std::string_view handle);

} // namespace x3d::x3drc

#endif // X3DRC_ADDRESS_HPP
