// BindingStack.hpp — one bindable category's stack. Top = bound node. Transitions
// are reported through an Emit callback (decoupled from the context). The X3D
// binding protocol (ISO/IEC 19775-1 7.2.2). namespace x3d::runtime.
#ifndef X3D_RUNTIME_BINDING_STACK_HPP
#define X3D_RUNTIME_BINDING_STACK_HPP

#include <algorithm>
#include <functional>
#include <iterator>
#include <vector>

namespace x3d::nodes { class X3DNode; }

namespace x3d::runtime {
using x3d::nodes::X3DNode;

// kind of the latest viewpoint bind transition. Set by BindingSystem
// when a viewpoint stack mutation emits a bound/unbound transition; read by
// ViewpointBindSystem to distinguish §23.3.1 r5.1 (push: apply jump/retain)
// from r6.3 (pop: restore stored offset). Reset to None after each post-cascade.
enum class BindTransition { None, Push, Pop, UrlPush, UrlJump, PopContinuous, Reselect };

class BindingStack {
public:
  // emit(node, true)  => node became bound   (caller posts isBound TRUE  + bindTime)
  // emit(node, false) => node became unbound (caller posts isBound FALSE + bindTime)
  // §23.3.1: bindTime fires on every isBound transition, including unbind.
  using Emit = std::function<void(X3DNode *, bool)>;

  X3DNode *top() const { return stack_.empty() ? nullptr : stack_.back(); }
  X3DNode *belowTop() const { return stack_.size() < 2 ? nullptr : stack_[stack_.size() - 2]; }

  // set_bind TRUE: move/push node to top.
  void bind(X3DNode *node, const Emit &emit);

  // §23.2.5 menu selection removes the current entry. Avoid publishing a
  // temporary bind of the entry below it when replacing the top.
  void select(X3DNode *node, const Emit &emit);

  // set_bind FALSE: pop if top (next becomes bound), else just remove.
  void unbind(X3DNode *node, const Emit &emit);

  // Remove entries that will leave the scene before choosing the next top.
  template <typename Predicate>
  void removeBuriedIf(Predicate removed) {
    if (stack_.size() < 2) return;
    const auto topEntry = std::prev(stack_.end());
    stack_.erase(std::remove_if(stack_.begin(), topEntry, removed), topEntry);
  }

  // Startup default-bind: push + announce bound (no previous-top semantics).
  void pushDefault(X3DNode *node, const Emit &emit);

private:
  void remove(X3DNode *node);
  std::vector<X3DNode *> stack_;
};

} // namespace x3d::runtime
#endif // X3D_RUNTIME_BINDING_STACK_HPP
