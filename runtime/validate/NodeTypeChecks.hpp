#ifndef X3D_RUNTIME_VALIDATE_NODE_TYPE_CHECKS_HPP
#define X3D_RUNTIME_VALIDATE_NODE_TYPE_CHECKS_HPP

#include "x3d/nodes/X3DNode.hpp"

#include <typeinfo>
#include <unordered_map>

namespace x3d::runtime::validation_detail {

// A walk tests many unrelated interfaces on every node. Remember which
// casts can succeed once per dynamic C++ type, including extension classes.
// Only the booleans are shared. A matching rule still reads the current node.
template <class... Types> class NodeTypeChecks {
  template <class T> struct Test {
    bool matches;
  };

  struct Results : Test<Types>... {
    explicit Results(const nodes::X3DNode &node)
        : Test<Types>{dynamic_cast<const Types *>(&node) != nullptr}... {}
  };

  std::unordered_map<const std::type_info *, Results> results_;

public:
  struct Match {
    const nodes::X3DNode &node;
    const Results &results;

    template <class T> bool is() const { return static_cast<const Test<T> &>(results).matches; }

    template <class T> const T *as() const {
      return is<T>() ? dynamic_cast<const T *>(&node) : nullptr;
    }
  };

  Match operator()(const nodes::X3DNode &node) {
    return {node, results_.try_emplace(&typeid(node), node).first->second};
  }
};

} // namespace x3d::runtime::validation_detail

#endif
