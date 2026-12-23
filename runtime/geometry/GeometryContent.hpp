// GeometryContent.hpp — content identity of a geometry node's mesh inputs, so
// equal geometry (PROTO instances, Inline copies) shares one built mesh.
#ifndef X3D_RUNTIME_EXTRACT_GEOMETRY_CONTENT_HPP
#define X3D_RUNTIME_EXTRACT_GEOMETRY_CONTENT_HPP

#include "x3d/nodes/X3DNode.hpp"

#include <cstddef>
#include <functional>
#include <optional>
#include <unordered_map>

namespace x3d::runtime::extract::geometry_content {

/// Hashes of large values by address and size. PROTO copies share their field
/// storage, so each stored value is read once. Valid while no field is written.
struct ValueAddress {
  const void *data;
  std::size_t size;
  bool operator==(const ValueAddress &) const = default;
};
struct ValueAddressHash {
  std::size_t operator()(const ValueAddress &v) const {
    return std::hash<const void *>{}(v.data) ^ v.size;
  }
};
using ValueHashes = std::unordered_map<ValueAddress, std::size_t, ValueAddressHash>;

/// A hash of every field of `geometry` and its attribute nodes, or nullopt when
/// the mesh could depend on anything else: only listed standard geometry with
/// listed attribute nodes is eligible. DEF names, metadata and the other
/// annotations are ignored. The mesh of a Text also depends on the host's glyphs.
std::optional<std::size_t> hash(const x3d::nodes::X3DNode &geometry, ValueHashes &values);

/// Whether two nodes hash() accepted have bitwise equal mesh inputs.
bool equal(const x3d::nodes::X3DNode &a, const x3d::nodes::X3DNode &b);

} // namespace x3d::runtime::extract::geometry_content

#endif
