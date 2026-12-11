// X3DEventGraph.hpp
// The ROUTE table: forward fan-out map from a source field endpoint to its sinks.
#ifndef X3D_RUNTIME_EVENT_GRAPH_HPP
#define X3D_RUNTIME_EVENT_GRAPH_HPP

#include "X3DFieldAddress.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


/// An exact reflected field takes precedence over inputOutput aliases
/// (§4.4.2.2). Return the canonical entry so callers can reuse the lookup.
inline const FieldInfo *resolveReflectedField(const FieldTable &fields,
                                               std::string_view name) {
  for (const auto &f : fields)
    if (f.x3dName == name) return &f;

  if (name.starts_with("set_")) {
    const auto base = name.substr(4);
    for (const auto &f : fields)
      if (f.x3dName == base && f.access == AccessType::InputOutput) return &f;
  }

  if (name.size() > 8 && name.ends_with("_changed")) {
    const auto base = name.substr(0, name.size() - 8);
    for (const auto &f : fields)
      if (f.x3dName == base && f.access == AccessType::InputOutput) return &f;
  }

  return nullptr;
}

inline std::string resolveFieldAlias(const FieldTable &fields,
                                     const std::string &name) {
  if (const auto *field = resolveReflectedField(fields, name)) return field->x3dName;
  return name;
}

inline std::string resolveFieldAlias(const X3DNode *node,
                                     const std::string &name) {
  return node ? resolveFieldAlias(node->fields(), name) : name;
}

/**
 * @brief Directed routing graph of event ROUTEs, keyed by source field.
 * @details Each source `(node, field)` maps to the ordered list of sink
 *          endpoints it routes to (fan-out). Forward propagation only needs the
 *          source->sinks direction. Duplicate routes are ignored (X3D treats a
 *          repeated identical ROUTE as a no-op).
 */
class EventGraph {
public:
  void addRoute(const FieldAddress &from, const FieldAddress &to) {
    FieldAddress normFrom{from.node, resolveFieldAlias(from.node, from.field)};
    FieldAddress normTo{to.node, resolveFieldAlias(to.node, to.field)};
    auto &sinks = routes_[normFrom];
    for (const auto &existing : sinks) {
      if (existing == normTo) {
        return; // duplicate ROUTE: ignore
      }
    }
    sinks.push_back(normTo);
  }

  /**
   * @brief Remove the ROUTE from `from` to `to`, if present (else a no-op).
   * @details Mirrors addRoute for dynamic rerouting (X3D 19775-1 §4.3.7,
   *          Scripting/SAI deleteRoute). When the last sink for a source is
   *          removed the source key is erased so routeCount stays exact.
   */
  void removeRoute(const FieldAddress &from, const FieldAddress &to) {
    FieldAddress normFrom{from.node, resolveFieldAlias(from.node, from.field)};
    FieldAddress normTo{to.node, resolveFieldAlias(to.node, to.field)};
    auto it = routes_.find(normFrom);
    if (it == routes_.end()) {
      return;
    }
    auto &sinks = it->second;
    for (auto i = sinks.begin(); i != sinks.end(); ++i) {
      if (*i == normTo) {
        sinks.erase(i);
        break;
      }
    }
    if (sinks.empty()) {
      routes_.erase(it);
    }
  }

  /**
   * @brief Sinks routed from a source endpoint, or an empty list if none.
   */
  const std::vector<FieldAddress> &sinks(const FieldAddress &from) const {
    return canonicalSinks({from.node, resolveFieldAlias(from.node, from.field)});
  }

  /// Call `f(from, to)` for every ROUTE, in no particular order.
  template <class F> void forEachRoute(F &&f) const {
    for (const auto &[from, sinks] : routes_)
      for (const auto &to : sinks) f(from, to);
  }

  std::size_t routeCount() const {
    std::size_t n = 0;
    for (const auto &kv : routes_) {
      n += kv.second.size();
    }
    return n;
  }

    /// Clear before referenced nodes die to avoid dangling route endpoints.
  void clear() { routes_.clear(); }

  void removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
    for (auto it = routes_.begin(); it != routes_.end();) {
      if (nodes.count(it->first.node)) { it = routes_.erase(it); continue; }
      auto &sinks = it->second;
      sinks.erase(std::remove_if(sinks.begin(), sinks.end(), [&](const FieldAddress &a) {
        return nodes.count(a.node) != 0;
      }), sinks.end());
      if (sinks.empty()) it = routes_.erase(it);
      else ++it;
    }
  }

private:
  friend class EventCascade;

  const std::vector<FieldAddress> &canonicalSinks(const FieldAddress &from) const {
    static const std::vector<FieldAddress> empty;
    auto it = routes_.find(from);
    return it == routes_.end() ? empty : it->second;
  }

  std::unordered_map<FieldAddress, std::vector<FieldAddress>> routes_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EVENT_GRAPH_HPP
