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
#include <array>
#include <cstdint>
#include <span>
#include <stdexcept>
#include <string>
#include <deque>
#include <iterator>
#include <functional>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>
#include "CoreTypes.hpp"

namespace x3d::runtime {

class X3DExecutionContext;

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

// Compiled by the execution context for an effective, immutable generated
// field. Dynamic fields continue to resolve their write effects at delivery.
struct FieldWriteEffects {
  enum class Slot : std::uint8_t {
    Generic, ElapsedTime, Time, Fraction, PositionInput, OrientationInput,
    PositionOutput, OrientationOutput, Translation, Rotation
  };
  unsigned flags = 0;
  bool nodeField = false;
  bool referencesChanged = false;
  bool transform = false;
  bool pickMesh = false;
  bool animationValue = false;
  Slot slot = Slot::Generic;
};

/// The concrete factory types have immutable generated reflection tables.
inline bool isGeneratedType(const X3DNode &node) {
  const auto *type = &typeid(node);
  thread_local std::unordered_map<const std::type_info *, bool> types;
  auto it = types.find(type);
  if (it == types.end()) {
    const auto builtin = nodes::createX3DNode(node.nodeTypeName());
    const auto *generated = builtin.get();
    it = types.emplace(type, generated && typeid(*generated) == *type).first;
  }
  return it->second;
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
    pending_.emplace_back(endpoints_.intern(node, field), std::move(value), Origin::Seed);
    return true;
  }

  void postViewpointUrlBind(X3DNode *node) {
    pending_.push_back({endpoints_.intern(node, "set_bind"), SFBool{true}, Origin::ViewpointUrl});
  }

  void postViewpointSelection(X3DNode *node) {
    pending_.push_back({endpoints_.intern(node, "set_bind"), SFBool{true}, Origin::ViewpointSelection});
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
    DepthGuard hold{heldQueues_};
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
      staged.push_back({endpoints_.intern(a.node, a.field), std::move(value), Origin::Staged, std::move(previousNodes)});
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
        pending_.emplace_back(endpoints_.intern(node, field), std::move(value), Origin::Output);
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
    // An active drain holds a source address and a fan-out snapshot. Other
    // queues can be held while staging a batch or sampling continuous clocks.
    if (timestamp_ != 1 && processDepth_ == 0 && heldQueues_ == 0 &&
        (activeEndpoints_ < endpoints_.size() / 2 || activeEdges_ < fired_.size() / 2)) {
      // Rebind queued input before retiring the old indexes. Allocation
      // failure leaves every pending delivery attached to its original field.
      EndpointTable fresh;
      std::vector<std::size_t> targets;
      targets.reserve(pending_.size());
      for (const auto &d : pending_) {
        const auto &address = endpoints_[d.target].address;
        targets.push_back(fresh.intern(address.node, address.field));
      }
      endpoints_ = std::move(fresh);
      for (std::size_t i = 0; i < targets.size(); ++i) pending_[i].target = targets[i];
      fired_.clear();
      boundEdges_.clear();
    }
    if (++timestamp_ == 0) {
      for (std::size_t i = 0; i < endpoints_.size(); ++i) endpoints_.dispatch(i).produced = 0;
      for (auto &edge : boundEdges_) edge.stamp = 0;
      ++timestamp_;
    }
    activeEndpoints_ = 0;
    activeEdges_ = 0;
    endpoints_.rewind();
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
    DepthGuard drain{processDepth_};
    std::size_t newProductions = 0;
    while (!pending_.empty()) {
      // Drain only the eligible prefix. A callback can change the next
      // delivery's type, binding or filters, or drain the queue itself.
      if (std::holds_alternative<AnimationValue>(pending_.front().payload)) {
        newProductions += processAnimation();
        if (pending_.empty()) break;
      }
      Delivery d = std::move(pending_.front());
      pending_.pop_front();
      const auto &posted = endpoints_[d.target].address;
      if (removed_.count(posted.node) || frozen_.count(posted.node) || destroyed(posted.node)) continue;
      if (const auto *value = std::get_if<AnimationValue>(&d.payload))
        d.payload = Boxed{box(*value)};
      auto &[value, previousNodes] = std::get<Boxed>(d.payload);
      // An empty value is a re-read request (editNodeList): deliver the
      // field's value as it stands now.
      if (!value.has_value() && posted.node) {
        for (const auto &info : posted.node->fields())
          if (info.x3dName == posted.field && info.get) value = info.get(*posted.node);
        if (!value.has_value()) continue;
      }

      // Normalize field aliases before cap-check + delivery so that a seed
      // posted as `set_translation` and a ROUTE to `translation` share the
      // same per-field entry. §4.4.2.2 alias resolution.
      const FieldInfo *reflected = resolveEndpoint(d.target);
      auto &target = endpoints_.dispatch(d.target);
      const FieldAddress &norm = endpoints_[d.target].address;
      // Filters can drain the queue and grow the generated field table.
      const auto prepared = target.binding == noIndex ? std::nullopt
          : std::optional{generated_[target.binding].effects};
      const auto *effects = prepared ? &*prepared : nullptr;

      if (d.origin != Origin::Output && d.origin != Origin::Staged &&
          !acceptsInput(norm, value, effects))
        continue;

      if (normalizeInput_ && !(effects && effects->animationValue) &&
          d.origin != Origin::Output && d.origin != Origin::Staged)
        normalizeInput_(norm, value);

      // Normalize an incoming MFString only for an MFEnum setter. Plain
      // MFString fields and handlers receive the original list.
      const auto *enumField = reflected && reflected->isEnum() && carriesEnumTokens(value)
          ? reflected : nullptr;
      if (enumField && !normalizeEnumList(*norm.node, *enumField, value)) continue;
      const auto *tokens = enumField ? std::any_cast<std::string>(&value) : nullptr;
      if (!tokens) enumField = nullptr;
      if (enumField && d.origin != Origin::Seed &&
          !acceptsEnumString(*norm.node, *enumField, *tokens))
        continue;

      const bool firstProduction = target.produced != timestamp_;
      if (firstProduction) markProduced(target);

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
      BoundRoutes sinks;
      if (firstProduction || isInputOnly(norm)) {
        const auto bind = [&](const auto &list) { return bindRoutes(d.target, list); };
        if (reflected)
          sinks = graph_.bindSource(norm, target.routes, bind);
        else
          sinks = bind(graph_.canonicalSinks(norm.node, resolveFieldAlias(norm.node, norm.field)));
      }

      for (const auto &tap : deliveryTaps_) tap(norm, value, firstProduction);

      if (d.origin == Origin::Staged) {
        // Staged storage is already set. Keep the previous node slots alive
        // and supply them to the topology observer to account for removals.
        if (observer_)
          observer_(norm, std::move(previousNodes), value, effects);
        if (norm.node && !authorInputListeners_.empty() && !reflected)
          if (auto info = findEffectiveField(*norm.node, *authorFields_, norm.field))
            for (const auto &listener : authorInputListeners_)
              listener(norm, *info, value);
      } else if (enumField) {
        setEnumInput(*norm.node, *enumField, *tokens);
        if (observer_) observer_(norm, {}, value, effects);
      } else {
        OriginGuard guard{deliveryOrigin_, deliveryOrigin_};
        deliveryOrigin_ = d.origin;
        if (effects && effects->animationValue) {
          reflected->set(*norm.node, value);
          if (observer_) observer_(norm, {}, value, effects);
        } else {
          deliver(norm, reflected, value, effects);
        }
      }
      if (firstProduction) {
        ++newProductions; // only first-time productions count toward quiescence
      }

      // A generated enum uses its X3D field type on the wire, including
      // multiple distinct SFString elements for MFEnum.
      const auto edges = sinks.edges();
      if (edges.empty()) continue;
      std::any forwarded;
      if (reflected && reflected->getEnumString && value.has_value()) {
        if (reflected->type == X3DFieldType::MFEnum) {
          std::string normalized;
          forwarded = tokens ? parseEnumTokens(normalizedEnumInput(*norm.node, *reflected, *tokens, normalized))
                             : parseEnumTokens(reflected->getEnumString(*norm.node));
        } else if (reflected->type == X3DFieldType::SFEnum && !tokens) {
          forwarded = reflected->getEnumString(*norm.node);
        }
      }
      auto &routeValue = forwarded.has_value() ? forwarded : value;

      for (std::size_t i = 0; i < edges.size(); ++i) {
        auto &edge = boundEdges_[edges[i]];
        if (!fire(edge)) continue;
        if (i + 1 == edges.size())
          pending_.emplace_back(edge.target, std::move(routeValue), Origin::Route);
        else
          pending_.emplace_back(edge.target, routeValue, Origin::Route);
      }
    }
    return newProductions;
  }

  /// Register a callback invoked after each field is successfully delivered.
  /// Used by the runtime to feed the dirty-tracking layer; null by default.
  void setFieldObserver(std::function<void(const FieldAddress &)> obs) {
    observer_ = obs ? [obs = std::move(obs)](const FieldAddress &addr, std::any, const std::any &, const FieldWriteEffects *) {
      obs(addr);
    } : FieldObserver{};
  }

  void addInputFilter(std::function<bool(const FieldAddress &, const std::any &)> filter) {
    inputFilters_.push_back(std::move(filter));
    hasGeneralFilters_ = true;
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
    return acceptsInput(addr, value, nullptr);
  }

private:
  bool acceptsInput(const FieldAddress &addr, const std::any &value, const FieldWriteEffects *effects) const {
    if (frozen_.count(addr.node)) return false;
    if (fieldFilter_ && !fieldFilter_(addr, value, effects)) return false;
    for (const auto &filter : inputFilters_)
      if (!filter(addr, value)) return false;
    return true;
  }

public:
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

  struct OriginGuard {
    Origin &slot;
    Origin previous;
    ~OriginGuard() { slot = previous; }
  };

  static constexpr std::size_t noIndex = static_cast<std::size_t>(-1);
  using Slot = FieldWriteEffects::Slot;

  struct BoundRoute {
    std::size_t target;
    std::uint64_t stamp = 0;
  };

  // Snapshots name stable indexes in the edge table. The two common
  // fan-outs need no heap allocation, even on the reflected path.
  struct BoundRoutes {
    using Short = std::array<std::size_t, 2>;
    using Long = std::shared_ptr<const std::vector<std::size_t>>;
    std::variant<Short, Long> list = Short{noIndex, noIndex};

    std::span<const std::size_t> edges() const {
      if (const auto *s = std::get_if<Short>(&list)) {
        if (s->front() == noIndex) return {};
        return {s->data(), s->back() == noIndex ? 1u : 2u};
      }
      return *std::get<Long>(list);
    }
  };

  struct Endpoint {
    FieldAddress address;
    std::size_t hash = 0;
    std::size_t nextPosted = noIndex;
  };

  struct GeneratedField {
    const std::type_info *builtin;
    const FieldInfo *field;
    FieldWriteEffects effects;
  };

  struct Dispatch {
    X3DNode *node = nullptr;
    std::uint64_t produced = 0;
    std::size_t binding = noIndex;
    EventGraph::SourceBinding<BoundRoutes> routes{};
  };

  struct DepthGuard {
    std::size_t &depth;
    explicit DepthGuard(std::size_t &value) : depth(value) { ++depth; }
    ~DepthGuard() { --depth; }
  };

  class EndpointTable {
  public:
    // Both arrays stay live across callbacks. A typed drain only walks
    // dispatch records, without bringing field names into the working set.
    Dispatch &dispatch(std::size_t i) { return pages_[i / pageSize].dispatch[i % pageSize]; }
    Endpoint &operator[](std::size_t i) { return pages_[i / pageSize].entries[i % pageSize]; }
    const Endpoint &operator[](std::size_t i) const { return pages_[i / pageSize].entries[i % pageSize]; }
    std::size_t size() const { return size_; }
    void rewind() { last_ = noIndex; next_ = first_; posted_ = 0; }

    // Each producer slot names one field. Validate each recurring post
    // independently and bound the hints by the endpoint count. Occasional
    // cycle pulses are ordinary events and do not disturb this sequence.
    std::size_t animation(X3DNode *node, std::string_view field, Slot slot) {
      if (posted_ < posts_.size()) {
        const auto &p = posts_[posted_];
        if (p.node == node && p.slot == slot) {
          ++posted_;
          return p.target;
        }
      }
      const auto target = intern(node, field);
      const Post post{node, slot, target};
      if (posted_ < posts_.size()) posts_[posted_++] = post;
      else if (posts_.size() < size_) {
        posts_.push_back(post);
        ++posted_;
      }
      return target;
    }

    // Recurring producers usually enqueue in the same order. Remember the
    // last successor rather than relying on the order of first insertion:
    // an extra cycle-boundary output only disrupts its immediate neighbours.
    std::size_t intern(X3DNode *node, std::string_view field) {
      const auto matches = [&](const Endpoint &e) {
        return e.address.node == node && e.address.field == field;
      };
      if (next_ != noIndex) {
        const auto &entry = (*this)[next_];
        if (matches(entry)) {
          last_ = next_;
          next_ = entry.nextPosted;
          return last_;
        }
      }
      const auto hash = std::hash<X3DNode *>{}(node) ^ std::hash<std::string_view>{}(field);
      if (slots_.empty()) slots_.resize(16);
      auto slot = slotFor(hash);
      while (slots_[slot]) {
        const auto i = slots_[slot] - 1;
        const auto &entry = (*this)[i];
        if (entry.hash == hash && matches(entry)) return remember(i);
        slot = (slot + 1) & (slots_.size() - 1);
      }
      if (size_ >= slots_.size() / 2) {
        slots_.assign(slots_.size() * 2, 0);
        for (std::size_t i = 0; i < size_; ++i)
          slots_[vacantSlot((*this)[i].hash)] = i + 1;
        slot = vacantSlot(hash);
      }
      FieldAddress address{node, std::string(field)};
      if (size_ / pageSize == pages_.size()) pages_.emplace_back();
      dispatch(size_).node = node;
      const auto i = size_++;
      auto &entry = (*this)[i];
      entry.address = std::move(address);
      entry.hash = hash;
      slots_[slot] = i + 1;
      return remember(i);
    }

  private:
    std::size_t slotFor(std::size_t hash) const {
      hash = (hash ^ (hash >> 16)) * 0x9e3779b9u;
      return (hash ^ (hash >> 16)) & (slots_.size() - 1);
    }

    std::size_t vacantSlot(std::size_t hash) const {
      auto slot = slotFor(hash);
      while (slots_[slot]) slot = (slot + 1) & (slots_.size() - 1);
      return slot;
    }

    std::size_t remember(std::size_t index) {
      if (last_ == noIndex) first_ = index;
      else (*this)[last_].nextPosted = index;
      last_ = index;
      next_ = (*this)[index].nextPosted;
      return index;
    }

    // Each page is allocated at its final size. Enqueuing from a callback
    // can grow the page directory while its current field address stays live.
    static constexpr std::size_t pageSize = 64;
    struct Page {
      Page() : dispatch(pageSize), entries(pageSize) {}
      std::vector<Dispatch> dispatch;
      std::vector<Endpoint> entries;
    };
    struct Post { X3DNode *node; Slot slot; std::size_t target; };
    std::vector<Post> posts_;
    std::size_t posted_ = 0;
    std::vector<Page> pages_;
    std::size_t size_ = 0;
    std::size_t first_ = noIndex;
    std::size_t last_ = noIndex;
    std::vector<std::size_t> slots_; // index plus one, zero for an empty slot
    std::size_t next_ = noIndex;
  };

  // Keys borrow names only from immutable generated tables. The number
  // of bindings is bounded by the schema, independent of instance count.
  struct FieldKey {
    const std::type_info *type;
    std::string_view name;
    bool operator==(const FieldKey &) const = default;
  };
  struct FieldKeyHash {
    std::size_t operator()(const FieldKey &key) const noexcept {
      return std::hash<const std::type_info *>{}(key.type) ^ std::hash<std::string_view>{}(key.name);
    }
  };
  std::unordered_map<FieldKey, std::size_t, FieldKeyHash> fieldIndexes_;
  std::vector<GeneratedField> generated_;

  const FieldInfo *resolveEndpoint(std::size_t &index) {
    const auto &[node, name] = endpoints_[index].address;
    if (!node) return nullptr;
    const auto *type = &typeid(*node);
    auto &binding = endpoints_.dispatch(index).binding;
    if (binding != noIndex && generated_[binding].builtin == type)
      return generated_[binding].field;
    // The same address may now hold an extension with per-instance fields.
    binding = noIndex;
    // Share only immutable, exact generated matches. Aliases still have to
    // intern the canonical endpoint to share its production stamp.
    if (prepareField_) {
      auto it = fieldIndexes_.find({type, name});
      if (it != fieldIndexes_.end()) {
        binding = it->second;
        return generated_[binding].field;
      }
    }
    const auto *field = resolveReflectedField(node->fields(), name);
    if (field) {
      if (field->x3dName != name) index = endpoints_.intern(node, field->x3dName);
    } else {
      const auto author = authorFields_->authorFields(*node);
      if (!author.empty()) {
        auto canonical = resolveFieldAlias(author, name);
        if (canonical != name) index = endpoints_.intern(node, canonical);
        field = findField(*node, canonical);
      }
    }
    auto &canonical = endpoints_.dispatch(index).binding;
    canonical = noIndex;
    if (field && prepareField_ && isGeneratedType(*node) && isEffectiveReflectedField(*node, *field)) {
      const FieldKey key{type, field->x3dName};
      auto [it, inserted] = fieldIndexes_.try_emplace(key, generated_.size());
      if (inserted) {
        try {
          generated_.push_back({type, field, prepareField_(*node, *field)});
        } catch (...) {
          fieldIndexes_.erase(it);
          throw;
        }
      }
      canonical = it->second;
    }
    return field;
  }

  // Both representations occupy the same FIFO. The typed payload owns a
  // copy, just like a boxed event, even across a nested drain or graph edit.
  using AnimationValue = std::variant<SFTime, SFFloat, SFVec3f, SFRotation>;
  static std::any box(const AnimationValue &value) {
    return std::visit([](const auto &v) -> std::any { return v; }, value);
  }

  struct Boxed {
    std::any value;
    std::any previousNodes{};
  };

  struct Delivery {
    std::size_t target;
    Origin origin;
    std::variant<Boxed, AnimationValue> payload;

    Delivery(std::size_t to, std::any value, Origin from, std::any previous = {})
        : target(to), origin(from), payload(std::in_place_type<Boxed>, std::move(value), std::move(previous)) {}
    Delivery(std::size_t to, Origin from, const AnimationValue &value)
        : target(to), origin(from), payload(value) {}
  };

  void markProduced(Dispatch &target) {
    target.produced = timestamp_;
    ++activeEndpoints_;
  }

  bool fire(BoundRoute &edge) {
    if (edge.stamp == timestamp_) return false;
    edge.stamp = timestamp_;
    ++activeEdges_;
    return true;
  }

  std::size_t processAnimation();

  struct RouteEdge {
    std::size_t from;
    std::size_t to;
    bool operator==(const RouteEdge &) const = default;
  };

  struct RouteEdgeHash {
    std::size_t operator()(const RouteEdge &edge) const noexcept {
      return edge.from ^ (edge.to + 0x9e3779b97f4a7c15ULL + (edge.from << 6) + (edge.from >> 2));
    }
  };

  // The stamp belongs to the logical (source, destination) edge, including
  // when a callback removes and re-adds it in the same timestamp.
  BoundRoutes bindRoutes(std::size_t from, const std::shared_ptr<const EventGraph::SinkList> &sinks) {
    if (!sinks) return {};
    const auto bind = [&](const FieldAddress &sink) {
      const auto to = endpoints_.intern(sink.node, sink.field);
      auto [it, inserted] = fired_.try_emplace(RouteEdge{from, to}, boundEdges_.size());
      if (inserted) {
        try {
          boundEdges_.push_back({to});
        } catch (...) {
          fired_.erase(it);
          throw;
        }
      }
      return it->second;
    };
    BoundRoutes routes;
    auto &shortList = std::get<BoundRoutes::Short>(routes.list);
    if (sinks->size() <= shortList.size()) {
      std::transform(sinks->begin(), sinks->end(), shortList.begin(), bind);
    } else {
      auto list = std::make_shared<std::vector<std::size_t>>();
      list->reserve(sinks->size());
      std::transform(sinks->begin(), sinks->end(), std::back_inserter(*list), bind);
      routes.list = std::move(list);
    }
    return routes;
  }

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
        if (observer_) observer_(FieldAddress{addr.node, std::string(base)}, {}, value, nullptr);
      }
      return;
    }
  }

  // Deliver a value to one field endpoint via the node's reflection table, then
  // notify the field observer (the dirty-tracking feed). Fields with no writable
  // thunk are ignored; a ROUTE to an undeliverable field is a no-op.
  // See also X3DExecutionContext::writeField for the System-side equivalent.
  void deliver(const FieldAddress &addr, const FieldInfo *info, const std::any &value,
               const FieldWriteEffects *effects) {
    if (!addr.node) return;
    if (info) {
      if (info->set) {
        std::any retained = info->get && info->isNode() ? info->get(*addr.node) : std::any{};
        if (info->access == AccessType::InputOnly && info->type == X3DFieldType::MFNode)
          retained = editNodeList(addr, value, true);
        info->set(*addr.node, value);
        if (observer_) observer_(addr, std::move(retained), value, effects);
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
          if (observer_) observer_(addr, std::move(retained), value, effects);
          if (info.access == AccessType::InputOnly ||
              info.access == AccessType::InputOutput)
            for (const auto &listener : authorInputListeners_)
              listener(addr, info, value);
        } else if (info.access == AccessType::OutputOnly) {
          // Script outputs have no input setter. Publish the admitted value
          // here so readback and observers see the same value as the ROUTEs.
          std::any retained = info.get && info.isNode() ? info.get(*addr.node) : std::any{};
          authorFields_->setValue(*addr.node, addr.field, value);
          if (observer_) observer_(addr, std::move(retained), value, effects);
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
            Delivery{endpoints_.intern(addr.node, field), std::any{}, Origin::Seed});
      return std::any(std::move(retained));
    }
    return {};
  }

  // A node temporarily out of the scene cannot receive pending events. Its
  // timestamp guards survive if the same live instance is put back.
  void suspendNodes(const std::unordered_set<const X3DNode *> &nodes) {
    removed_.insert(nodes.begin(), nodes.end());
    pending_.erase(std::remove_if(pending_.begin(), pending_.end(), [&](const Delivery &d) {
      return nodes.count(endpoints_[d.target].address.node) != 0;
    }), pending_.end());
  }

  void forgetDispatchHistory(const std::unordered_set<const X3DNode *> &nodes) {
    if (nodes.empty()) return;
    for (std::size_t i = 0; i < endpoints_.size(); ++i) {
      auto &entry = endpoints_.dispatch(i);
      if (entry.produced == timestamp_ && nodes.contains(entry.node)) {
        entry.produced = 0;
        --activeEndpoints_;
      }
    }
    for (auto &[edge, index] : fired_)
      if (boundEdges_[index].stamp == timestamp_ &&
          (nodes.contains(endpoints_[edge.from].address.node) || nodes.contains(endpoints_[edge.to].address.node))) {
        boundEdges_[index].stamp = 0;
        --activeEdges_;
      }
  }

  template <class Sample> void sampleBeforePending(Sample sample) {
    if (pending_.empty()) {
      sample();
      return;
    }
    DepthGuard hold{heldQueues_};
    auto inputs = std::exchange(pending_, {});
    try {
      sample();
    } catch (...) {
      pending_.insert(pending_.end(), std::make_move_iterator(inputs.begin()),
                      std::make_move_iterator(inputs.end()));
      throw;
    }
    pending_.swap(inputs);
    process(false);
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
  using FieldObserver = std::function<void(const FieldAddress &, std::any, const std::any &, const FieldWriteEffects *)>;
  FieldWriteEffects (*prepareField_)(const X3DNode &, const FieldInfo &) = nullptr;
  std::function<bool(const FieldAddress &, const std::any &, const FieldWriteEffects *)> fieldFilter_;
  FieldObserver observer_;
  X3DExecutionContext *context_ = nullptr;
  bool hasGeneralFilters_ = false;
  std::vector<std::function<bool(const FieldAddress &, const std::any &)>> inputFilters_;
  void (*normalizeInput_)(const FieldAddress &, std::any &) = nullptr;
  std::vector<AuthorInputListener> authorInputListeners_;
  std::vector<DeliveryTap> deliveryTaps_;
  // Per-timestamp guards (reset by beginTimestamp). They persist across the
  // several process() calls one tick may make (the §4.4.8.3 step-4 re-eval
  // loop), so the per-field cap bounds the whole tick — not just one drain.
  std::unordered_map<RouteEdge, std::size_t, RouteEdgeHash> fired_;
  std::vector<BoundRoute> boundEdges_;
  std::size_t activeEdges_ = 0;
  EndpointTable endpoints_;
  std::size_t heldQueues_ = 0;
  std::size_t activeEndpoints_ = 0;
  std::uint64_t timestamp_ = 1;
};

} // namespace x3d::runtime

#endif // X3D_RUNTIME_EVENT_CASCADE_HPP
