// BindingSystem.hpp — owns one BindingStack per bindable category, enrols bindable
// nodes from a Scene, wires each node's set_bind handler to drive its stack, and
// default-binds the first of each category. Decoupled from X3DExecutionContext via
// a Poster (post an event) + Clock (current time) callback — so there is no include
// cycle with the context. Context-owned, purely event-driven. namespace x3d::runtime.
#ifndef X3D_RUNTIME_BINDING_SYSTEM_HPP
#define X3D_RUNTIME_BINDING_SYSTEM_HPP

#include "CallbackLifetime.hpp"
#include "FieldRead.hpp"
#include "BindingStack.hpp"
#include "x3d/nodes/X3DBindableNode.hpp"
#include "x3d/nodes/X3DInterfaceRegistry.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "X3DScene.hpp"

#include <any>
#include <algorithm>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace x3d::runtime {
using namespace x3d::core;
using namespace x3d::nodes;

class BindingSystem {
public:
  BindingSystem() = default;
  // User-owned poster/clock/sink captures can run code from their destructors.
  // Revoke before either those captures or the binding maps start destruction.
  ~BindingSystem() { if (!retireCallbacks()) std::terminate(); }
  BindingSystem(const BindingSystem &) = delete;
  BindingSystem &operator=(const BindingSystem &) = delete;
  BindingSystem(BindingSystem &&) = delete;
  BindingSystem &operator=(BindingSystem &&) = delete;

  [[nodiscard]] bool retireCallbacks() noexcept { return callbacks_.retire(); }
  bool canRetireCallbacks() const noexcept { return callbacks_.canRetire(); }

  using Poster = std::function<void(X3DNode *, const std::string &, std::any)>;
  using Clock = std::function<double()>;
  using TransitionSink = std::function<void(BindTransition)>;

  // Enrol every bindable node; wire its set_bind handler to post via `poster`.
  void enrollScene(const Scene &scene, Poster poster, Clock clock,
                   TransitionSink sink = {}) {
    poster_ = std::move(poster);
    clock_ = std::move(clock);
    sink_ = std::move(sink);
    std::unordered_set<const X3DNode *> seen;
    for (const auto &root : scene.rootNodes)
      walk(root.get(), seen);
    for (const auto &peer : scene.protoPeerNodes)
      walk(peer.get(), seen);
  }

  // Dynamically loaded Inline content is enrolled without initial binding.
  void enrollAdditional(X3DNode *root) {
    std::unordered_set<const X3DNode *> seen;
    walk(root, seen);
  }

  // Bind the first enrolled node of each category that has no current top.
  // Runs at build time (no active cascade) -> set isBound + bindTime directly
  // via reflection (§23.3.1 case 1: "during loading" bindTime must be emitted).
  void bindDefaults() {
    const double t = clock_();
    BindingStack::Emit emit = [t](X3DNode *n, bool bound) {
      setIsBound(n, bound);
      setBindTime(n, t);
    };
    for (auto &kv : enrolled_) {
      const std::string &cat = kv.first;
      if (!kv.second.empty() && !stacks_[cat].top()) {
        if (sink_ && cat == "Viewpoint") sink_(BindTransition::Push);
        stacks_[cat].pushDefault(kv.second.front(), emit);
      }
    }
  }

  X3DNode *bound(const std::string &category) const {
    auto it = stacks_.find(category);
    return it == stacks_.end() ? nullptr : it->second.top();
  }

  // §7.2.2 r9 / §23.3.1 r9: a deleted bound node behaves as set_bind FALSE
  // pop it from its stack so the next entry becomes bound (isBound/bindTime).
  void removeNode(X3DNode *node) {
    if (!node || !poster_) return;
    const std::string cat = category(node);
    if (auto *b = dynamic_cast<X3DBindableNode *>(node))
      b->setOnSet_bindHandler({});
    auto enrolled = enrolled_.find(cat);
    if (enrolled != enrolled_.end()) {
      auto &v = enrolled->second;
      v.erase(std::remove(v.begin(), v.end(), node), v.end());
    }
    auto it = stacks_.find(cat);
    if (it == stacks_.end()) return;
    BindingStack::Emit emit = [this, node](X3DNode *t, bool bound) {
      if (t == node) {
        setIsBound(t, false);
        setBindTime(t, clock_());
      } else {
        poster_(t, "isBound", std::any(SFBool(bound)));
        poster_(t, "bindTime", std::any(SFTime(clock_())));
      }
    };
    // signal Pop before unbinding (after, the top has changed).
    if (sink_ && it->first == "Viewpoint" && it->second.top() == node)
      sink_(BindTransition::Pop);
    it->second.unbind(node, emit);
  }

  // Category of a bindable node: viewpoint family / background family / own type.
  static std::string category(X3DNode *n) {
    if (X3DInterfaceRegistry::nodeImplements(n, InterfaceId::X3DViewpointNode))
      return "Viewpoint";
    if (X3DInterfaceRegistry::nodeImplements(n, InterfaceId::X3DBackgroundNode))
      return "Background";
    return n->nodeTypeName();
  }

private:
  // Write an output field directly via reflection (bypasses the event cascade).
  template <typename T>
  static void setField(X3DNode *n, const char *name, T value) {
    for (const auto &f : n->fields())
      if (f.x3dName == name && f.set) { f.set(*n, std::any(T(value))); return; }
  }
  static void setIsBound(X3DNode *n, bool bound) { setField(n, "isBound", SFBool(bound)); }
  static void setBindTime(X3DNode *n, double t)  { setField(n, "bindTime", SFTime(t)); }

  void enroll(X3DNode *node) {
    auto *b = dynamic_cast<X3DBindableNode *>(node);
    if (!b) return;
    const std::string cat = category(node);
    enrolled_[cat].push_back(node);
    b->setOnSet_bindHandler(callbacks_.guard([this, node, cat](const SFBool &v) {
      BindingStack::Emit emit = [this](X3DNode *t, bool bound) {
        // §23.3.1: bindTime fires on every isBound transition (bind and unbind).
        poster_(t, "isBound", std::any(SFBool(bound)));
        poster_(t, "bindTime", std::any(SFTime(clock_())));
      };
      if (v) {
        if (sink_ && cat == "Viewpoint") sink_(BindTransition::Push);
        stacks_[cat].bind(node, emit);
      } else {
        if (sink_ && cat == "Viewpoint" && stacks_[cat].top() == node)
          sink_(BindTransition::Pop);
        stacks_[cat].unbind(node, emit);
      }
    }));
  }

  void walk(X3DNode *n, std::unordered_set<const X3DNode *> &seen) {
    // Binding state is per node. Keep the first depth-first encounter so
    // shared placements never change which Viewpoint is the default.
    if (!n || !seen.insert(n).second) return;
    enroll(n);
    forEachChildNode(*n, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &c) {
      walk(c.get(), seen);
    });
  }

  CallbackLifetime callbacks_;
  Poster poster_;
  Clock clock_;
  TransitionSink sink_;
  std::unordered_map<std::string, BindingStack> stacks_;
  std::unordered_map<std::string, std::vector<X3DNode *>> enrolled_;
};

} // namespace x3d::runtime
#endif // X3D_RUNTIME_BINDING_SYSTEM_HPP
