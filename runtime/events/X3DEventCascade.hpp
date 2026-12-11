// X3DEventCascade.hpp
// The event cascade engine: propagates field events along an EventGraph in a
// single timestamp with fan-out and per-route loop-breaking.
#ifndef X3D_RUNTIME_EVENT_CASCADE_HPP
#define X3D_RUNTIME_EVENT_CASCADE_HPP

#include "X3DEventGraph.hpp"
#include "X3DFieldAddress.hpp"
#include "DynamicField.hpp"   // author-field (Script) delivery fallback
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <any>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <deque>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {


/// resolveFieldAlias() over the node's effective fields: the generated table
/// first, then its author fields, so `set_xxx` / `xxx_changed` also name an
/// inputOutput field added through the DynamicFieldStore (§4.4.2.2).
inline std::string resolveFieldAlias(const X3DNode *node, const DynamicFieldStore &store,
                                     const std::string &name) {
  if (!node) return name;
  if (const auto *field = resolveReflectedField(node->fields(), name))
    return field->x3dName;
  const std::vector<FieldInfo> author = store.authorFields(*node);
  return author.empty() ? name : resolveFieldAlias(author, name);
}

/**
 * @brief Drives a single logical timestamp over an EventGraph.
 * @details ISO/IEC 19775-1 §4.4.8.3 limits OUTPUT events and ROUTEs, not
 *          inputOnly delivery occurrences. Each ROUTE fires at most once.
 *          postOutputEvent queues a generated outputOnly value; first-admitted
 *          wins before field storage, observers or ROUTEs can see that value.
 *          All inputOnly arrivals (including fan-in and equal repeats) reach
 *          their handlers. First-admitted is our selection policy, not a
 *          uniquely required ISO ordering of simultaneous events.
 *
 *          postEvent also admits the first generated outputOnly seed. Repeated
 *          input seeds can still update their fields, but a field that already
 *          produced an output cannot send another value to a newly added ROUTE.
 *
 *          Guards span every process(false) drain in one timestamp. A fresh
 *          process() or beginTimestamp() opens a new logical timestamp.
 */
class EventCascade {
public:
  explicit EventCascade(const EventGraph &graph,
      std::shared_ptr<DynamicFieldStore> fields = std::make_shared<DynamicFieldStore>())
      : graph_(graph), authorFields_(std::move(fields)) {
    if (!authorFields_) throw std::invalid_argument("null author-field owner");
  }

  DynamicFieldStore &authorFields() const { return *authorFields_; }

  /// Queue external input or a legacy direct seed. Repeated input
  /// occurrences deliver; generated outputs should use postOutputEvent.
  /// Returns false when a generated enum field rejects its input tokens.
  bool postEvent(X3DNode *node, const std::string &field, std::any value) {
    if (node && carriesEnumTokens(value)) {
      if (const auto *info = findField(*node, resolveFieldAlias(node, field)); info && info->isEnum()) {
        if (!normalizeEnumList(*node, *info, value)) return false;
        if (const auto *tokens = std::any_cast<std::string>(&value);
            tokens && !acceptsEnumString(*node, *info, *tokens))
          return false;
      }
    }
    pending_.emplace_back(FieldAddress{node, field}, std::move(value), Origin::Seed);
    return true;
  }

  void postViewpointUrlBind(X3DNode *node) {
    pending_.push_back({FieldAddress{node, "set_bind"}, SFBool{true}, Origin::ViewpointUrl});
  }

  void postViewpointSelection(X3DNode *node) {
    pending_.push_back({FieldAddress{node, "set_bind"}, SFBool{true}, Origin::ViewpointSelection});
  }

  bool deliveringViewpointUrlBind() const { return deliveryOrigin_ == Origin::ViewpointUrl; }
  bool deliveringViewpointSelection() const { return deliveryOrigin_ == Origin::ViewpointSelection; }

  struct RetainedInput {
    FieldAddress target;
    std::any value;
  };

  /// What happened to one retained input when its batch was staged.
  enum class IngressOutcome : std::uint8_t {
    Applied,  ///< Stored before the tick's cascade ran.
    Filtered, ///< An input filter dropped it; storage is unchanged.
  };

  /// Check a retained input without touching storage. Returns an empty string
  /// when it can be staged, otherwise the reason it cannot. The target must be
  /// an inputOutput field named canonically (no set_/_changed alias) with
  /// a setter, and the value must hold the field's C++ type. An enum field also
  /// takes its X3D token string(s), which must all be known tokens.
  static std::string checkRetained(const RetainedInput &input, const DynamicFieldStore *fields = nullptr) {
    const auto &a = input.target;
    if (!a.node) return "null retained ingress node";
    std::optional<FieldInfo> authored;
    const FieldInfo *f = findField(*a.node, a.field);
    if (!f && fields) {
      authored = findEffectiveField(*a.node, *fields, a.field);
      if (authored) f = &*authored;
    }
    if (!f) return "unknown field " + a.field;
    if (f->access != AccessType::InputOutput)
      return "retained ingress requires an inputOutput field: " + a.field;
    if (f->isEnum()) {
      if (carriesEnumTokens(input.value)) {
        auto normalized = input.value;
        if (!normalizeEnumList(*a.node, *f, normalized))
          return "invalid enum token list for " + a.field;
        if (const auto *tokens = std::any_cast<std::string>(&normalized)) {
          if (!acceptsEnumString(*a.node, *f, *tokens))
            return "unknown enum token for " + a.field;
          return {};
        }
      }
      if (!f->set || !f->get || f->get(*a.node).type() != input.value.type())
        return "value type does not match " + a.field;
      return {};
    }
    if (!f->set) return "retained ingress requires a field setter: " + a.field;
    if (!anyMatchesFieldType(input.value, f->type))
      return "value type does not match " + a.field;
    return {};
  }

  // Install a retained batch before any observer or handler runs. Every input
  // is checked first (checkRetained); if any fails, invalid_argument names the
  // first failing index and nothing is stored. Then each input passes the
  // input filters and is stored, in batch order. Delivery below announces
  // these occurrences without setting storage twice. A setter that throws after
  // the check can still leave earlier inputs stored; callers must retire or
  // fault that execution. Returns one outcome per input, in batch order.
  template <class Admit, class TrackPlacement>
  std::vector<IngressOutcome> stageRetained(const std::vector<RetainedInput> &batch,
                                           Admit admit, TrackPlacement trackPlacement) {
    for (std::size_t i = 0; i < batch.size(); ++i)
      if (auto why = checkRetained(batch[i], authorFields_.get()); !why.empty())
        throw std::invalid_argument("retained ingress input " + std::to_string(i) + ": " + why);
    std::vector<IngressOutcome> outcomes;
    outcomes.reserve(batch.size());
    std::deque<Delivery> staged;
    for (const auto &input : batch) {
      const auto &a = input.target;
      if (!admit(a, input.value) || !acceptsInput(a, input.value)) {
        outcomes.push_back(IngressOutcome::Filtered);
        continue;
      }
      const auto f = findEffectiveField(*a.node, *authorFields_, a.field);
      auto value = input.value;
      if (normalizeInput_) normalizeInput_(a, value);
      std::any previousNodes = f->isNode() && f->get ? f->get(*a.node) : std::any{};
      if (f->isEnum() && carriesEnumTokens(value)) {
        auto normalized = value;
        if (!normalizeEnumList(*a.node, *f, normalized))
          throw std::logic_error("validated retained enum input could not be normalized");
        setEnumInput(*a.node, *f, std::any_cast<const std::string &>(normalized));
      } else
        f->set(*a.node, value);
      if (f->isNode()) trackPlacement(a, value);
      staged.push_back({a, std::move(value), Origin::Staged, std::move(previousNodes)});
      outcomes.push_back(IngressOutcome::Applied);
    }
    pending_.insert(pending_.begin(), staged.begin(), staged.end());
    return outcomes;
  }

  /// Queue a generated outputOnly value without first mutating node storage.
  /// Validates the writable endpoint now; admission happens when drained. Only
  /// the first admitted value in this timestamp reaches the setter, observer,
  /// or ROUTEs. No synchronous emission or acceptance is implied by queueing.
  /// inputOutput needs a distinct input/output-side contract and is not covered
  /// by this deliberately scoped primitive. Unknown/unwritable/non-outputOnly
  /// endpoints throw invalid_argument; value types follow postEvent's contract.
  void postOutputEvent(X3DNode *node, const std::string &field, std::any value) {
    if (node) {
      const auto *info = findField(*node, field);
      std::optional<FieldInfo> authored;
      if (!info || !isEffectiveReflectedField(*node, *info)) {
        authored = findEffectiveField(*node, *authorFields_, field);
        info = authored ? &*authored : nullptr;
      }
      if (info && info->access == AccessType::OutputOnly && info->set) {
        pending_.emplace_back(FieldAddress{node, field}, std::move(value), Origin::Output);
        return;
      }
    }
    throw std::invalid_argument("postOutputEvent requires a writable outputOnly field");
  }

  /**
   * @brief Begin a new timestamp: clear the per-field/per-edge produced guards.
   * @details A "timestamp" is one logical instant of event processing, which may
   *          span several `process()` calls (the §4.4.8.3 step-4 re-evaluation
   *          loop alternates System updates with cascade drains). The per-field
   *          cap  and per-edge guard must persist across those drains, so
   *          they are reset here — once per timestamp — not inside `process()`.
   *          `process(freshTimestamp=true)` (the default) calls this for the
   *          common standalone one-shot drain.
   */
  void beginTimestamp() {
    fired_.clear();
    produced_.clear();
  }

  void removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
    suspendNodes(nodes);
    forgetDispatchHistory(nodes);
  }

  /**
   * @brief Drain breadth-first; admit generated output before field mutation.
   * @param freshTimestamp True opens a timestamp for an outermost drain; nested
   *        drains always continue it. False preserves guards across the enclosing
   *        timestamp's System/cascade passes.
   * @return Number of newly reached field endpoints, used for quiescence.
   *         Input occurrences are not deduplicated by this bookkeeping set.
   */
  std::size_t process(bool freshTimestamp = true) {
    // A callback may request a nested drain. It joins the active cascade;
    // only an outermost fresh drain may reset timestamp guards.
    if (freshTimestamp && processDepth_ == 0) beginTimestamp();
    struct DrainGuard {
      std::size_t &depth;
      explicit DrainGuard(std::size_t &value) : depth(value) { ++depth; }
      ~DrainGuard() { --depth; }
    } drain{processDepth_};
    std::size_t newProductions = 0;
    while (!pending_.empty()) {
      Delivery d = std::move(pending_.front());
      pending_.pop_front();
      if (removed_.count(d.target.node) || frozen_.count(d.target.node) || destroyed(d.target.node)) continue;
      // An empty value is a re-read request (editNodeList): deliver the
      // field's value as it stands now.
      if (!d.value.has_value() && d.target.node) {
        for (const auto &info : d.target.node->fields())
          if (info.x3dName == d.target.field && info.get) d.value = info.get(*d.target.node);
        if (!d.value.has_value()) continue;
      }

      // Normalize field aliases before cap-check + delivery so that a seed
      // posted as `set_translation` and a ROUTE to `translation` share the
      // same per-field entry. §4.4.2.2 alias resolution.
      FieldAddress &norm = d.target;
      const FieldInfo *reflected = nullptr;
      if (norm.node) {
        reflected = resolveReflectedField(norm.node->fields(), norm.field);
        if (reflected) {
          if (reflected->x3dName != norm.field) norm.field = reflected->x3dName;
        } else {
          const auto author = authorFields_->authorFields(*norm.node);
          if (!author.empty()) {
            norm.field = resolveFieldAlias(author, norm.field);
            reflected = findField(*norm.node, norm.field);
          }
        }
      }

      if (d.origin != Origin::Output && d.origin != Origin::Staged &&
          !acceptsInput(norm, d.value))
        continue;

      if (normalizeInput_ && d.origin != Origin::Output && d.origin != Origin::Staged)
        normalizeInput_(norm, d.value);

      // Normalize an incoming MFString only for an MFEnum setter. Plain
      // MFString fields and handlers receive the original list.
      const auto *enumField = reflected && reflected->isEnum() && carriesEnumTokens(d.value)
          ? reflected : nullptr;
      if (enumField && !normalizeEnumList(*norm.node, *enumField, d.value)) continue;
      const auto *tokens = enumField ? std::any_cast<std::string>(&d.value) : nullptr;
      if (!tokens) enumField = nullptr;
      if (enumField && d.origin != Origin::Seed &&
          !acceptsEnumString(*norm.node, *enumField, *tokens))
        continue;

      const bool firstProduction = produced_.insert(norm);

      // Admit the selected output before reflection mutates its backing field.
      // A suppressed value must never leak into readback or observers. Keep
      // the legacy cap for routed value-bearing destinations, but an inputOnly
      // arrival is an occurrence, not production of an output field (§4.4.8.5).
      if (!firstProduction) {
        const auto field = d.origin == Origin::Seed && norm.node
            ? findEffectiveField(*norm.node, *authorFields_, norm.field) : std::nullopt;
        if (d.origin == Origin::Output || (field && field->access == AccessType::OutputOnly) ||
            (d.origin == Origin::Route && !isInputOnly(norm)))
          continue;
      }

      // Snapshot sinks before callbacks can mutate the graph. A later input
      // can change an inputOutput value, but it cannot produce a second output
      // for an edge added after the first production of this timestamp.
      std::shared_ptr<const EventGraph::SinkList> sinks;
      if (firstProduction || isInputOnly(norm)) {
        if (reflected) sinks = graph_.canonicalSinks(norm.node, norm.field);
        else sinks = graph_.canonicalSinks(norm.node, resolveFieldAlias(norm.node, norm.field));
      }

      for (const auto &tap : deliveryTaps_) tap(norm, d.value, firstProduction);

      if (d.origin == Origin::Staged) {
        // Staged storage is already set. Keep the previous node slots alive
        // and supply them to the topology observer to account for removals.
        if (observer_)
          observer_(norm, std::move(d.previousNodes), d.value);
        if (norm.node && !authorInputListeners_.empty() && !reflected)
          if (auto info = findEffectiveField(*norm.node, *authorFields_, norm.field))
            for (const auto &listener : authorInputListeners_)
              listener(norm, *info, d.value);
      } else if (enumField) {
        setEnumInput(*norm.node, *enumField, *tokens);
        if (observer_) observer_(norm, {}, d.value);
      } else {
        struct OriginGuard {
          Origin &slot;
          Origin previous;
          ~OriginGuard() { slot = previous; }
        } guard{deliveryOrigin_, deliveryOrigin_};
        deliveryOrigin_ = d.origin;
        deliver(norm, reflected, d.value);
      }
      if (firstProduction) {
        ++newProductions; // only first-time productions count toward quiescence
      }

      // A generated enum uses its X3D field type on the wire, including
      // multiple distinct SFString elements for MFEnum.
      if (!sinks) continue;
      std::any forwarded;
      if (reflected && reflected->getEnumString && d.value.has_value()) {
        if (reflected->type == X3DFieldType::MFEnum) {
          std::string normalized;
          forwarded = tokens ? parseEnumTokens(normalizedEnumInput(*norm.node, *reflected, *tokens, normalized))
                             : parseEnumTokens(reflected->getEnumString(*norm.node));
        } else if (reflected->type == X3DFieldType::SFEnum && !tokens) {
          forwarded = reflected->getEnumString(*norm.node);
        }
      }
      auto &routeValue = forwarded.has_value() ? forwarded : d.value;

      for (const auto &sink : *sinks) {
        const bool last = &sink == &sinks->back();
        if (fired_.insert(RouteEdge::View{norm, sink})) {
          if (last)
            pending_.emplace_back(sink, std::move(routeValue), Origin::Route);
          else
            pending_.emplace_back(sink, routeValue, Origin::Route);
        }
      }
    }
    return newProductions;
  }

  /// Register a callback invoked after each field is successfully delivered.
  /// Used by the runtime to feed the dirty-tracking layer; null by default.
  void setFieldObserver(std::function<void(const FieldAddress &)> obs) {
    observer_ = obs ? [obs = std::move(obs)](const FieldAddress &addr, std::any, const std::any &) {
      obs(addr);
    } : FieldObserver{};
  }

  void addInputFilter(std::function<bool(const FieldAddress &, const std::any &)> filter) {
    inputFilters_.push_back(std::move(filter));
  }

  /// Called for every admitted delivery, in delivery order, before the value
  /// reaches the field. `first` is false when the field already received a
  /// value in this timestamp (a system re-posting during the quiescence loop,
  /// or fan-in to an inputOnly field). Taps read; they must not post events or
  /// edit ROUTEs.
  using DeliveryTap =
      std::function<void(const FieldAddress &, const std::any &, bool first)>;
  void addDeliveryTap(DeliveryTap tap) { deliveryTaps_.push_back(std::move(tap)); }

  bool acceptsInput(const FieldAddress &addr, const std::any &value) const {
    if (frozen_.count(addr.node)) return false;
    for (const auto &filter : inputFilters_)
      if (!filter(addr, value)) return false;
    return true;
  }

  /// Called when an event is delivered to an author-declared inputOnly or
  /// inputOutput field (e.g. a Script's eventIn, ISO/IEC 19775-1 §29.2): the
  /// target, the field's reflection entry, and the value. The script layer
  /// registers here so a ROUTEd event runs the script's handler (inputOnly) or
  /// updates the script's view of the field (inputOutput) in the same cascade.
  /// The
  /// listener may post events (they join this timestamp) and add or remove
  /// ROUTEs (process() snapshots sinks before delivering).
  using AuthorInputListener = std::function<void(
      const FieldAddress &, const FieldInfo &, const std::any &)>;
  void addAuthorInputListener(AuthorInputListener listener) {
    authorInputListeners_.push_back(std::move(listener));
  }

private:
  enum class Origin { Seed, Output, Route, Staged, ViewpointUrl, ViewpointSelection };

  struct Delivery {
    FieldAddress target;
    std::any value;
    Origin origin;
    std::any previousNodes{};
  };

  struct RouteEdge {
    struct View {
      const FieldAddress &from;
      const FieldAddress &to;
    };
    RouteEdge(View edge) : from(edge.from), to(edge.to) {}
    FieldAddress from;
    FieldAddress to;
    bool operator==(View o) const {
      return from == o.from && to == o.to;
    }
  };

  struct RouteEdgeHash {
    std::size_t operator()(RouteEdge::View e) const noexcept {
      std::size_t h1 = std::hash<FieldAddress>{}(e.from);
      std::size_t h2 = std::hash<FieldAddress>{}(e.to);
      return h1 ^ (h2 + 0x9e3779b97f4a7c15ULL + (h1 << 6) + (h1 >> 2));
    }
  };

  // Recurring animations usually visit the same endpoints and edges in runs.
  // Keep their keys indexed and mark admission by timestamp. The next entry
  // is only a lookup hint: a different order or a repeat uses the same guard.
  template <class Key, class Hash = std::hash<Key>>
  class DispatchSet {
  public:
    template <class Value>
    bool insert(Value &&key) {
      if (hint_ < entries_.size() && entries_[hint_].key == key)
        return admit(hint_);
      const auto hash = Hash{}(key);
      if (slots_.empty()) slots_.resize(16);
      auto slot = slotFor(hash);
      while (slots_[slot]) {
        const auto index = slots_[slot] - 1;
        const auto &entry = entries_[index];
        if (entry.hash == hash && entry.key == key) return admit(index);
        slot = next(slot);
      }
      // Linear probing needs spare slots. Grow only when adding a new key.
      if (entries_.size() >= slots_.size() / 2) {
        slots_.resize(slots_.size() * 2);
        rebuildSlots();
        slot = vacantSlot(hash);
      }
      entries_.push_back({hash, std::forward<Value>(key), timestamp_});
      slots_[slot] = entries_.size();
      hint_ = entries_.size();
      ++active_;
      return true;
    }

    void clear() {
      // Bound retained keys when the working set shrinks or keeps changing.
      // On wrap, discard every old stamp before reusing it.
      if (++timestamp_ == 0 || active_ < entries_.size() - active_) {
        entries_.clear();
        std::fill(slots_.begin(), slots_.end(), 0);
      }
      active_ = 0;
      hint_ = 0;
    }

    template <class Predicate>
    void eraseIf(Predicate remove) {
      if (std::erase_if(entries_, [&](const Entry &entry) {
            if (!remove(entry.key)) return false;
            if (entry.timestamp == timestamp_) --active_;
            return true;
          }))
        rebuildSlots();
    }

  private:
    struct Entry {
      std::size_t hash;
      Key key;
      std::uint64_t timestamp;
    };

    bool admit(std::size_t index) {
      hint_ = index + 1;
      auto &entry = entries_[index];
      if (entry.timestamp == timestamp_) return false;
      entry.timestamp = timestamp_;
      ++active_;
      return true;
    }

    std::size_t slotFor(std::size_t hash) const {
      // Mix in the upper bits before masking, since node pointers are aligned.
      hash = (hash ^ (hash >> 16)) * 0x9e3779b9u;
      return (hash ^ (hash >> 16)) & (slots_.size() - 1);
    }

    std::size_t next(std::size_t slot) const {
      return (slot + 1) & (slots_.size() - 1);
    }

    std::size_t vacantSlot(std::size_t hash) const {
      auto slot = slotFor(hash);
      while (slots_[slot]) slot = next(slot);
      return slot;
    }

    void rebuildSlots() {
      std::fill(slots_.begin(), slots_.end(), 0);
      for (std::size_t i = 0; i < entries_.size(); ++i)
        slots_[vacantSlot(entries_[i].hash)] = i + 1;
    }

    std::vector<Entry> entries_;
    // Zero is empty; an occupied slot holds the entry index plus one.
    std::vector<std::size_t> slots_;
    std::uint64_t timestamp_ = 0;
    std::size_t active_ = 0;
    std::size_t hint_ = 0;
  };

  static bool carriesEnumTokens(const std::any &value) {
    return value.type() == typeid(std::string) || value.type() == typeid(MFString);
  }

  static bool normalizeEnumList(const X3DNode &node, const FieldInfo &field, std::any &value) {
    const auto *list = std::any_cast<MFString>(&value);
    if (!list || field.type != X3DFieldType::MFEnum) return true;
    auto wire = x3d::codec::enumInputTokens(x3d::codec::formatValue(X3DFieldType::MFString, value),
                                          node.nodeTypeName(), field.x3dName);
    // The token setter accepts several separators, but one X3D MFString
    // element must stay one token. Only codec field defaults may replace an
    // empty element, such as FontStyle.justify's two default axes.
    if (!std::ranges::equal(*list, parseEnumTokens(wire), [](const auto &item, const auto &token) {
          return item.empty() || item == token;
        }))
      return false;
    value = std::move(wire);
    return true;
  }

  static void setEnumInput(X3DNode &node, const FieldInfo &field,
                           const std::string &tokens) {
    std::string normalized;
    field.setEnumString(node, normalizedEnumInput(node, field, tokens, normalized));
  }

  static bool acceptsEnumString(const X3DNode &node, const FieldInfo &field,
                                const std::string &tokens) {
    if (!field.setEnumString || !field.getEnumString) return false;

    // The codec setter skips unknown choices. Round-trip through a scratch
    // generated node to detect them without touching live storage or firing
    // callbacks. MF tokens may use any separator accepted by the codec. One
    // scratch node per type is kept, so a routed enum delivery does not
    // allocate a node.
    thread_local std::unordered_map<std::string, std::shared_ptr<X3DNode>> scratchByType;
    auto &scratch = scratchByType[node.nodeTypeName()];
    if (!scratch) scratch = x3d::nodes::createX3DNode(node.nodeTypeName());
    if (!scratch) return false;
    const auto *scratchField = findField(*scratch, field.x3dName);
    if (!scratchField || scratchField->type != field.type ||
        !scratchField->setEnumString || !scratchField->getEnumString)
      return false;
    std::string normalized;
    const auto &input = normalizedEnumInput(node, field, tokens, normalized);
    scratchField->setEnumString(*scratch, input);
    const auto parsed = scratchField->getEnumString(*scratch);
    return field.type == X3DFieldType::SFEnum
        ? !input.empty() && parsed == input
        : parseEnumTokens(parsed) == parseEnumTokens(input);
  }

  static const std::string &normalizedEnumInput(const X3DNode &node, const FieldInfo &field,
                                                 const std::string &tokens,
                                                 std::string &normalized) {
    if (field.x3dName != "justify" || tokens.find("\"\"") == std::string::npos)
      return tokens;
    normalized = x3d::codec::enumInputTokens(tokens, node.nodeTypeName(), field.x3dName);
    return normalized;
  }

  bool isInputOnly(const FieldAddress &addr) const {
    if (!addr.node) return false;
    const auto info = findEffectiveField(*addr.node, *authorFields_, addr.field);
    return info && info->access == AccessType::InputOnly;
  }

  // An inputOnly set_xxx beside an initializeOnly xxx of the same type replaces
  // that field's value: Extrusion set_spine, ElevationGrid set_height, the
  // set_coordIndex and set_index families (§13.3.4-§13.3.6, §11.4). The field
  // observer then sees xxx change, which is what rebuilds the geometry.
  void replaceInitialValue(const FieldAddress &addr, const FieldInfo &input,
                           const std::any &value) {
    if (input.access != AccessType::InputOnly || addr.field.rfind("set_", 0) != 0)
      return;
    const auto base = std::string_view(addr.field).substr(4);
    for (const auto &paired : addr.node->fields()) {
      if (paired.x3dName != base) continue;
      if (paired.access == AccessType::InitializeOnly && paired.type == input.type &&
          paired.set) {
        paired.set(*addr.node, value);
        if (observer_) observer_(FieldAddress{addr.node, std::string(base)}, {}, value);
      }
      return;
    }
  }

  // Deliver a value to one field endpoint via the node's reflection table, then
  // notify the field observer (the dirty-tracking feed). Fields with no writable
  // thunk are ignored; a ROUTE to an undeliverable field is a no-op.
  // See also X3DExecutionContext::writeField for the System-side equivalent.
  void deliver(const FieldAddress &addr, const FieldInfo *info, const std::any &value) {
    if (!addr.node) return;
    if (info) {
      if (info->set) {
        std::any retained = info->get && info->isNode() ? info->get(*addr.node) : std::any{};
        if (info->access == AccessType::InputOnly && info->type == X3DFieldType::MFNode)
          retained = editNodeList(addr, value, true);
        info->set(*addr.node, value);
        if (observer_) observer_(addr, std::move(retained), value);
        replaceInitialValue(addr, *info, value);
      }
      return;
    }
    // Author fields (e.g. a Script node's <field> children) are not in the static
    // fields() table — they live in the per-node dynamic-field store. Fall back to
    // it so ROUTEs into a Script's inputOnly/inputOutput fields actually deliver
    // (the embedder's ScriptSystem then picks the value up post-cascade).
    for (FieldInfo &info : authorFields_->authorFields(*addr.node)) {
      if (info.x3dName == addr.field) {
        if (info.set) {
          std::any retained = info.get &&
              (info.type == X3DFieldType::SFNode || info.type == X3DFieldType::MFNode)
              ? info.get(*addr.node) : std::any{};
          info.set(*addr.node, value);
          if (observer_) observer_(addr, std::move(retained), value);
          if (info.access == AccessType::InputOnly ||
              info.access == AccessType::InputOutput)
            for (const auto &listener : authorInputListeners_)
              listener(addr, info, value);
        } else if (info.access == AccessType::OutputOnly) {
          // Script outputs have no input setter. Publish the admitted value
          // here so readback and observers see the same value as the ROUTEs.
          std::any retained = info.get && info.isNode() ? info.get(*addr.node) : std::any{};
          authorFields_->setValue(*addr.node, addr.field, value);
          if (observer_) observer_(addr, std::move(retained), value);
        }
        return;
      }
    }
  }

  /// X3D §10.2.1: addChildren appends nodes not already among the children;
  /// removeChildren removes the listed nodes, ignoring absent ones. The same
  /// edit semantics apply to trimmingContour. Deliver the updated list in
  /// this cascade so the field is marked dirty and its changed ROUTEs fire.
  std::any editNodeList(const FieldAddress &addr, const std::any &value,
                        bool publish) {
    const bool add =
        addr.field == "addChildren" || addr.field == "addTrimmingContour";
    const char *field;
    if (addr.field == "addChildren" || addr.field == "removeChildren")
      field = "children";
    else if ((addr.field == "addTrimmingContour" ||
              addr.field == "removeTrimmingContour") &&
             addr.node->nodeTypeName() == "NurbsTrimmedSurface")
      field = "trimmingContour";
    else
      return {};
    using Nodes = std::vector<std::shared_ptr<X3DNode>>;
    const Nodes *delta = std::any_cast<Nodes>(&value);
    if (!delta)
      return {};
    for (const auto &info : addr.node->fields()) {
      if (info.x3dName != field || info.type != X3DFieldType::MFNode ||
          !info.get || !info.set)
        continue;
      Nodes retained = std::any_cast<Nodes>(info.get(*addr.node));
      Nodes nodes = retained;
      if (add) {
        for (const auto &n : *delta)
          if (n && std::find(nodes.begin(), nodes.end(), n) == nodes.end())
            nodes.push_back(n);
      } else {
        std::erase_if(nodes, [&](const auto &c) {
          return std::find(delta->begin(), delta->end(), c) != delta->end();
        });
      }
      // Apply now so a later add/remove in this cascade sees this result, then
      // queue a re-read of the final value for dirty tracking and fan-out.
      if (nodes == retained)
        return {};
      info.set(*addr.node, std::any(std::move(nodes)));
      if (publish)
        pending_.push_back(
            Delivery{FieldAddress{addr.node, field}, std::any{}, Origin::Seed});
      return std::any(std::move(retained));
    }
    return {};
  }

  // A node temporarily out of the scene cannot receive pending events. Its
  // timestamp guards survive if the same live instance is put back.
  void suspendNodes(const std::unordered_set<const X3DNode *> &nodes) {
    removed_.insert(nodes.begin(), nodes.end());
    pending_.erase(std::remove_if(pending_.begin(), pending_.end(), [&](const Delivery &d) {
      return nodes.count(d.target.node) != 0;
    }), pending_.end());
  }

  void forgetDispatchHistory(const std::unordered_set<const X3DNode *> &nodes) {
    if (nodes.empty()) return;
    produced_.eraseIf([&](const FieldAddress &addr) { return nodes.contains(addr.node); });
    fired_.eraseIf([&](const RouteEdge &edge) {
      return nodes.contains(edge.from.node) || nodes.contains(edge.to.node);
    });
  }

  friend class X3DExecutionContext;
  void bindAuthorFields(const std::shared_ptr<DynamicFieldStore> &fields) {
    authorFields_ = fields;
  }
  const EventGraph &graph_;
  std::shared_ptr<DynamicFieldStore> authorFields_;
  std::deque<Delivery> pending_;
  Origin deliveryOrigin_ = Origin::Seed;
  std::unordered_set<const X3DNode *> removed_;
  std::unordered_set<const X3DNode *> frozen_; // §10.4.2 StaticGroup descendants
  // Routed nodes outside the scene, by owner (X3DExecutionContext::addRoute):
  // a delivery to one that has been destroyed is dropped.
  std::unordered_map<const X3DNode *, std::weak_ptr<X3DNode>> loose_;
  bool destroyed(const X3DNode *node) const {
    if (loose_.empty()) return false;
    const auto it = loose_.find(node);
    return it != loose_.end() && it->second.expired();
  }
  std::size_t processDepth_ = 0;  // nested drains share the active timestamp
  // (address, retained old node value or empty, delivered value)
  using FieldObserver = std::function<void(const FieldAddress &, std::any, const std::any &)>;
  FieldObserver observer_;
  std::vector<std::function<bool(const FieldAddress &, const std::any &)>> inputFilters_;
  void (*normalizeInput_)(const FieldAddress &, std::any &) = nullptr;
  std::vector<AuthorInputListener> authorInputListeners_;
  std::vector<DeliveryTap> deliveryTaps_;
  // Per-timestamp guards (reset by beginTimestamp). They persist across the
  // several process() calls one tick may make (the §4.4.8.3 step-4 re-eval
  // loop), so the per-field cap bounds the whole tick — not just one drain.
  DispatchSet<RouteEdge, RouteEdgeHash> fired_;  // per-ROUTE-edge guard
  DispatchSet<FieldAddress> produced_;  // reachability + scoped output cap
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EVENT_CASCADE_HPP
