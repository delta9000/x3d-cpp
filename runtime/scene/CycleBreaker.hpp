// Sever containment back-edges while preserving shared DAG paths.
// Path-based walks cannot use a global visited set.
// See docs/wiki/explanation/decisions/0016-cycle-breaker.md.
#ifndef X3D_RUNTIME_CYCLE_BREAKER_HPP
#define X3D_RUNTIME_CYCLE_BREAKER_HPP

#include "x3d/nodes/X3DNode.hpp"
#include "x3d/core/X3DReflection.hpp"
#include "X3DScene.hpp"

#include <any>
#include <memory>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {
using namespace x3d::core;

// Sever every containment back-edge so `scene` becomes a DAG. Returns the number
// of edges removed (0 for any well-formed scene -> a no-op on valid content).
inline int breakContainmentCycles(Scene &scene) {
  std::unordered_set<const X3DNode *> onStack;  // gray: on the current DFS path
  std::unordered_set<const X3DNode *> done;     // black: subtree fully validated
  int severed = 0;

  // Iterative DFS: this runs first on every load, before any depth-guarded
  // walker, so a deep graph (Inline chains, embedder-built scenes) must not
  // grow the native stack. Back-edges are severed when a node is entered; the
  // path is the same for all of its fields, so this matches a recursive walk.
  struct Frame {
    X3DNode *node;
    std::vector<X3DNode *> children;  // kept children, in field order
    std::size_t next = 0;
  };
  std::vector<Frame> stack;
  auto enter = [&](X3DNode *n) {
    onStack.insert(n);
    Frame frame{n, {}};
    for (const auto &f : n->fields()) {
      if (!f.get || !f.set) continue;  // need read and write to re-seat the field
      if (f.type == X3DFieldType::SFNode) {
        auto c = std::any_cast<std::shared_ptr<X3DNode>>(f.get(*n));
        if (!c) continue;
        if (onStack.count(c.get())) {        // back-edge -> sever
          f.set(*n, std::any(std::shared_ptr<X3DNode>{}));
          ++severed;
        } else {
          frame.children.push_back(c.get());
        }
      } else if (f.type == X3DFieldType::MFNode) {
        auto v = std::any_cast<std::vector<std::shared_ptr<X3DNode>>>(f.get(*n));
        std::vector<std::shared_ptr<X3DNode>> kept;
        kept.reserve(v.size());
        bool changed = false;
        for (const auto &c : v) {
          if (c && onStack.count(c.get())) {  // back-edge -> drop this child
            ++severed;
            changed = true;
            continue;
          }
          kept.push_back(c);
          if (c) frame.children.push_back(c.get());
        }
        if (changed) f.set(*n, std::any(kept));
      }
    }
    stack.push_back(std::move(frame));
  };

  for (const auto &root : scene.rootNodes) {
    if (!root || done.count(root.get())) continue;
    enter(root.get());
    while (!stack.empty()) {
      Frame &top = stack.back();
      if (top.next < top.children.size()) {
        X3DNode *c = top.children[top.next++];
        if (!done.count(c) && !onStack.count(c)) enter(c);
        continue;
      }
      onStack.erase(top.node);
      done.insert(top.node);
      stack.pop_back();
    }
  }
  return severed;
}

}  // namespace x3d::runtime
#endif  // X3D_RUNTIME_CYCLE_BREAKER_HPP
