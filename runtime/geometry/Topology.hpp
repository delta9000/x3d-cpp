#ifndef X3D_RUNTIME_EXTRACT_TOPOLOGY_HPP
#define X3D_RUNTIME_EXTRACT_TOPOLOGY_HPP
namespace x3d::runtime::extract {
// Primitive topology the `indices` run describes. Default Triangles keeps
// mesh output for surface geometry unchanged.
enum class Topology { Triangles, Lines, Points };
} // namespace x3d::runtime::extract
#endif
