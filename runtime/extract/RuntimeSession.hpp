// Full session queries, including pick paths, node lookup and Script services.
// Tick and extraction clients can include RuntimeSessionDecl.hpp directly.
#ifndef X3D_RUNTIME_SESSION_HPP
#define X3D_RUNTIME_SESSION_HPP

#include "RuntimeSessionDecl.hpp"
#include "NodePath.hpp"
#include "PickSystem.hpp"
#include "ScriptSystem.hpp"

#include <cstddef>
#include <string_view>
#include <vector>

namespace x3d::runtime {

/// One occurrence on a pick path. An empty field indexes a scene's roots.
/// The Inline mount or expanded PROTO primary is itself the scope entry.
struct PickPathStep {
  const X3DNode *node = nullptr;
  std::string_view field;
  std::size_t index = 0;
  const Scene *inlineScene = nullptr;
  const ProtoInstance *protoInstance = nullptr;
};

struct PickHit : PickResult {
  extract::RenderItemId itemId = extract::kInvalidRenderItemId;
  std::vector<PickPathStep> steps; ///< Same nodes as path, with slots and scopes.
};

struct PickHits {
  std::vector<PickHit> hits;
  std::size_t total = 0; ///< Includes hits beyond the requested capacity.
  bool budgetExceeded = false;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_SESSION_HPP
