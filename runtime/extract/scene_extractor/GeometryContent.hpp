// GeometryContent.hpp — content identity of a geometry node's mesh inputs, so
// equal geometry (PROTO instances, Inline copies) shares one built mesh.
#ifndef X3D_RUNTIME_EXTRACT_GEOMETRY_CONTENT_HPP
#define X3D_RUNTIME_EXTRACT_GEOMETRY_CONTENT_HPP

#include "x3d/nodes/X3DNode.hpp"

#include <cstddef>
#include <optional>

namespace x3d::runtime::extract::geometry_content {

/// A hash of every field of `geometry` and its attribute nodes, or nullopt when
/// the mesh could depend on anything else: only the listed polygonal, line and
/// point geometry with listed attribute nodes and no metadata is eligible.
std::optional<std::size_t> hash(const x3d::nodes::X3DNode &geometry);

/// Whether two nodes hash() accepted have bitwise equal mesh inputs.
bool equal(const x3d::nodes::X3DNode &a, const x3d::nodes::X3DNode &b);

} // namespace x3d::runtime::extract::geometry_content

#endif
