// X3DEventGraph.hpp
// The ROUTE table: forward fan-out map from a source field endpoint to its sinks.
#ifndef X3D_RUNTIME_EVENT_GRAPH_HPP
#define X3D_RUNTIME_EVENT_GRAPH_HPP

#include "X3DFieldAddress.hpp"
#include "x3d/nodes/X3DNode.hpp"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <utility>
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
    auto field = resolveFieldAlias(from.node, from.field);
    FieldAddress normTo{to.node, resolveFieldAlias(to.node, to.field)};
    const auto sources = routes_.find(field);
    routesChanged();
    if (sources == routes_.end()) {
      NodeRoutes nodes;
      nodes.try_emplace(from.node, normTo);
      routes_.emplace(std::move(field), std::move(nodes));
      ++edits_;
      return;
    }
    auto [source, inserted] = sources->second.try_emplace(from.node, normTo);
    const auto &sinks = *source->second.sinks;
    if (!inserted) {
      if (std::find(sinks.begin(), sinks.end(), normTo) != sinks.end()) return;
      source->second.edit().push_back(std::move(normTo));
    }
    ++edits_;
  }

  /**
   * @brief Remove the ROUTE from `from` to `to`, if present (else a no-op).
   * @details Mirrors addRoute for dynamic rerouting (X3D 19775-1 §4.3.7,
   *          Scripting/SAI deleteRoute). When the last sink for a source is
   *          removed the source key is erased so routeCount stays exact.
   */
  void removeRoute(const FieldAddress &from, const FieldAddress &to) {
    const auto sources = routes_.find(resolveFieldAlias(from.node, from.field));
    if (sources == routes_.end()) return;
    const auto source = sources->second.find(from.node);
    if (source == sources->second.end()) return;
    const FieldAddress normTo{to.node, resolveFieldAlias(to.node, to.field)};
    routesChanged();
    auto &sinks = source->second.edit();
    edits_ += std::erase(sinks, normTo);
    if (sinks.empty()) sources->second.erase(source);
    if (sources->second.empty()) routes_.erase(sources);
  }

  /**
   * @brief Sinks routed from a source endpoint, or an empty list if none.
   */
  const std::vector<FieldAddress> &sinks(const FieldAddress &from) const {
    static const std::vector<FieldAddress> empty;
    const auto list = canonicalSinks(from.node, resolveFieldAlias(from.node, from.field));
    return list ? *list : empty;
  }

  /// Call `f(from, to)` for every ROUTE, in no particular order.
  template <class F> void forEachRoute(F &&f) const {
    for (const auto &[field, sources] : routes_)
      for (const auto &[node, fanout] : sources) {
        const FieldAddress from{node, field};
        for (const auto &to : *fanout.sinks) f(from, to);
      }
  }

  std::size_t routeCount() const {
    std::size_t n = 0;
    for (const auto &[field, sources] : routes_)
      for (const auto &[node, fanout] : sources) n += fanout.sinks->size();
    return n;
  }

  /// Moves when a ROUTE was added or removed, not for an edit without effect.
  std::uint64_t edits() const { return edits_; }

  /// Clear before referenced nodes die to avoid dangling route endpoints.
  void clear() {
    routesChanged();
    edits_ += !routes_.empty();
    routes_.clear();
  }

  void removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
    routesChanged();
    for (auto field = routes_.begin(); field != routes_.end();) {
      auto &sources = field->second;
      for (auto source = sources.begin(); source != sources.end();) {
        if (nodes.contains(source->first)) {
          source = sources.erase(source);
          ++edits_;
          continue;
        }
        auto &sinks = source->second.edit();
        edits_ += std::erase_if(sinks, [&](const FieldAddress &sink) { return nodes.contains(sink.node); });
        if (sinks.empty()) source = sources.erase(source);
        else ++source;
      }
      if (sources.empty()) field = routes_.erase(field);
      else ++field;
    }
  }

private:
  friend class EventCascade;

  using SinkList = std::vector<FieldAddress>;
  struct Fanout {
    explicit Fanout(const FieldAddress &to) : sinks(std::make_shared<SinkList>(1, to)) {}
    SinkList &edit() {
      // A callback can edit the graph while a drain holds the old sink list.
      if (sinks.use_count() > 1) sinks = std::make_shared<SinkList>(*sinks);
      return *sinks;
    }
    std::shared_ptr<SinkList> sinks;
  };

  std::shared_ptr<const SinkList> canonicalSinks(X3DNode *node, const std::string &field) const {
    const auto sources = routes_.find(field);
    if (sources == routes_.end()) return {};
    const auto source = sources->second.find(node);
    return source == sources->second.end() ? nullptr : source->second.sinks;
  }

  // A reader can bind the destinations once while the graph is unchanged.
  // Copies share the revision until either graph is edited. Keeping the
  // previous token alive makes assignment and address reuse unambiguous.
  template <class T> struct SourceBinding {
    std::shared_ptr<const char> revision;
    T value{};
  };

  template <class T, class Bind>
  T bindSource(const FieldAddress &from, SourceBinding<T> &source, Bind bind) const {
    if (!revision_) return bind(canonicalSinks(from.node, from.field)); // moved-from graph
    if (source.revision != revision_) {
      source.value = bind(canonicalSinks(from.node, from.field));
      source.revision = revision_;
    }
    return source.value;
  }

  void routesChanged() {
    if (revision_.use_count() != 1) revision_ = std::make_shared<const char>();
  }

  std::shared_ptr<const char> revision_ = std::make_shared<const char>();
  std::uint64_t edits_ = 0;

  // Many nodes route the same fields. A field name with no ROUTEs can miss
  // before touching a node table. A hit then needs only a pointer lookup.
  using NodeRoutes = std::unordered_map<X3DNode *, Fanout>;
  std::unordered_map<std::string, NodeRoutes> routes_;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EVENT_GRAPH_HPP
