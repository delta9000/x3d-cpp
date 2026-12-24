// ManagedChildren.hpp — children of a running scene that follow a changing list,
// such as the 3D Tiles content in view.
#ifndef X3D_RUNTIME_MANAGED_CHILDREN_HPP
#define X3D_RUNTIME_MANAGED_CHILDREN_HPP

#include "CoreTypes.hpp"

#include <functional>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace x3d::runtime {
class RuntimeSession;
class X3DDocument;

class ManagedChildren {
public:
  struct Entry {
    std::shared_ptr<const void> key; ///< What it shows. The same key keeps its nodes.
    std::function<X3DDocument()> make;
  };
  /// Make `children` of `parent` hold what the entries make: nodes of a new key
  /// are added and those of a missing key removed. Other children stay. Throws
  /// SceneEditError, and what `make` throws, with the changes so far kept. A
  /// later call goes on from there. Call it between ticks.
  void show(RuntimeSession &session, X3DNode &parent, std::span<const Entry> entries);

private:
  std::vector<std::pair<std::shared_ptr<const void>, MFNode>> shown_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_MANAGED_CHILDREN_HPP
