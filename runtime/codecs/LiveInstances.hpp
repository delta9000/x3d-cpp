// The PROTO instance a live node is, for writing one node of a running scene.
#ifndef X3D_LIVE_INSTANCES_HPP
#define X3D_LIVE_INSTANCES_HPP

#include "CoreTypes.hpp"

#include <functional>
#include <memory>

namespace x3d::runtime {
class ProtoInstance;
} // namespace x3d::runtime

namespace x3d::codec {

/// The instance `node` is the primary node of, with its fieldValues as they
/// are now; null for a node of a built-in type.
using LiveInstances =
    std::function<std::shared_ptr<const runtime::ProtoInstance>(const nodes::X3DNode &node)>;

} // namespace x3d::codec

#endif // X3D_LIVE_INSTANCES_HPP
