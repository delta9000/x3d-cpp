// Event posting, breadth-first delivery and per-timestamp guards.
#include "X3DEventCascade.hpp"
#include "execution_context/X3DEventCascadeDetail.hpp"
#include "FieldRead.hpp"
#include "X3DEventGraph.hpp"
#include "x3d/nodes/X3DNode.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <utility>

namespace x3d::runtime {

std::string resolveFieldAlias(const X3DNode *node, const DynamicFieldStore &store,
                              const std::string &name) {
  if (!node) return name;
  if (const auto *field = resolveReflectedField(node->fields(), name))
    return field->x3dName;
  const auto author = store.authorFieldList(*node);
  return author->empty() ? name : resolveFieldAlias(*author, name);
}

bool isGeneratedType(const X3DNode &node) {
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

std::span<const std::size_t> EventCascade::BoundRoutes::edges() const {
  if (const auto *s = std::get_if<Short>(&list)) {
    if (s->front() == noIndex) return {};
    return {s->data(), s->back() == noIndex ? 1u : 2u};
  }
  return *std::get<Long>(list);
}

EventCascade::EndpointTable::Page::Page() : dispatch(pageSize), entries(pageSize) {}

struct EventCascade::EndpointTable::Post { X3DNode *node; Slot slot; std::size_t target; };

EventCascade::DepthGuard::DepthGuard(std::size_t &value) : depth(value) { ++depth; }
EventCascade::DepthGuard::~DepthGuard() { --depth; }

std::shared_ptr<DynamicFieldStore> EventCascade::makeAuthorFields() {
  return std::make_shared<DynamicFieldStore>();
}

EventCascade::EventCascade(const EventGraph &graph, std::shared_ptr<DynamicFieldStore> fields)
    : graph_(graph), authorFields_(std::move(fields)) {
  if (!authorFields_) throw std::invalid_argument("null author-field owner");
}

EventCascade::EventCascade(const EventCascade &) = default;
EventCascade::EventCascade(EventCascade &&) = default;
EventCascade::~EventCascade() = default;

DynamicFieldStore &EventCascade::authorFields() const { return *authorFields_; }

bool EventCascade::postEvent(X3DNode *node, const std::string &field, std::any value) {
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

void EventCascade::postViewpointUrlBind(X3DNode *node) {
  pending_.push_back({endpoints_.intern(node, "set_bind"), SFBool{true}, Origin::ViewpointUrl});
}

void EventCascade::postViewpointSelection(X3DNode *node) {
  pending_.push_back({endpoints_.intern(node, "set_bind"), SFBool{true}, Origin::ViewpointSelection});
}

bool EventCascade::deliveringViewpointUrlBind() const { return deliveryOrigin_ == Origin::ViewpointUrl; }

bool EventCascade::deliveringViewpointSelection() const { return deliveryOrigin_ == Origin::ViewpointSelection; }

std::string EventCascade::checkRetained(const RetainedInput &input, const DynamicFieldStore *fields) {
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

void EventCascade::postOutputEvent(X3DNode *node, const std::string &field, std::any value) {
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

void EventCascade::beginTimestamp() {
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

void EventCascade::removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
  suspendNodes(nodes);
  forgetDispatchHistory(nodes);
}

std::size_t EventCascade::process(bool freshTimestamp) {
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
    const auto *animation = std::get_if<AnimationValue>(&d.payload);
    Boxed reflectedValue;
    if (animation) reflectedValue.value = box(*animation);
    auto &[value, nodes] = animation ? reflectedValue : std::get<Boxed>(d.payload);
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
          (d.origin == Origin::Route && !isInputOnly(norm))) {
        if (!reflected && field) reportUnsent(norm, *field, value);
        continue;
      }
      if (!reflected && field && field->access == AccessType::InputOutput) reportUnsent(norm, *field, value);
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
        observer_(norm, std::move(nodes), value, effects);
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
        deliver(norm, reflected, value, effects, nodes);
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
        forwarded = parseEnumTokens(
            tokens ? canonicalEnumTokens(normalizedEnumInput(*norm.node, *reflected, *tokens, normalized))
                   : reflected->getEnumString(*norm.node));
      } else if (reflected->type == X3DFieldType::SFEnum) {
        forwarded = tokens ? canonicalEnumTokens(*tokens) : reflected->getEnumString(*norm.node);
      }
    }
    auto &routeValue = forwarded.has_value() ? forwarded : value;

    for (std::size_t i = 0; i < edges.size(); ++i) {
      auto &edge = boundEdges_[edges[i]];
      if (!fire(edge)) continue;
      // A wide fan-out takes the reflected path, but native animation
      // fields never normalize the payload. Keep its inline representation
      // so each destination can check typed delivery on its own turn.
      if (animation && effects && effects->animationValue)
        pending_.emplace_back(edge.target, Origin::Route, *animation);
      else if (i + 1 == edges.size())
        pending_.emplace_back(edge.target, std::move(routeValue), Origin::Route);
      else
        pending_.emplace_back(edge.target, routeValue, Origin::Route);
    }
  }
  return newProductions;
}

void EventCascade::setFieldObserver(std::function<void(const FieldAddress &)> obs) {
  observer_ = obs ? [obs = std::move(obs)](const FieldAddress &addr, std::any, const std::any &, const FieldWriteEffects *) {
    obs(addr);
  } : FieldObserver{};
}

void EventCascade::addInputFilter(std::function<bool(const FieldAddress &, const std::any &)> filter) {
  inputFilters_.push_back(std::move(filter));
  hasGeneralFilters_ = true;
}

void EventCascade::addDeliveryTap(DeliveryTap tap) { deliveryTaps_.push_back(std::move(tap)); }

bool EventCascade::acceptsInput(const FieldAddress &addr, const std::any &value) const {
  return acceptsInput(addr, value, nullptr);
}

bool EventCascade::acceptsInput(const FieldAddress &addr, const std::any &value,
                                const FieldWriteEffects *effects) const {
  if (frozen_.count(addr.node)) return false;
  if (fieldFilter_ && !fieldFilter_(addr, value, effects)) return false;
  for (const auto &filter : inputFilters_)
    if (!filter(addr, value)) return false;
  return true;
}

void EventCascade::addAuthorInputListener(AuthorInputListener listener) {
  authorInputListeners_.push_back(std::move(listener));
}

void EventCascade::addUnsentListener(AuthorInputListener listener) {
  unsentListeners_.push_back(std::move(listener));
}

void EventCascade::reportUnsent(const FieldAddress &addr, const FieldInfo &field, const std::any &value) const {
  if (unsentListeners_.empty()) return;
  if (field.access == AccessType::InputOutput) {
    const auto sinks = graph_.canonicalSinks(addr.node, field.x3dName);
    if (!sinks || sinks->empty()) return; // nothing to send it to
  }
  for (const auto &listener : unsentListeners_) listener(addr, field, value);
}

bool EventCascade::Endpoint::matches(X3DNode *node, std::string_view field) const {
  return address.node == node && address.field == field;
}

EventCascade::Endpoint &EventCascade::EndpointTable::operator[](std::size_t i) {
  return pages_[i / pageSize].entries[i % pageSize];
}

const EventCascade::Endpoint &EventCascade::EndpointTable::operator[](std::size_t i) const {
  return pages_[i / pageSize].entries[i % pageSize];
}

std::size_t EventCascade::EndpointTable::size() const { return size_; }

void EventCascade::EndpointTable::rewind() {
  last_ = noIndex;
  next_ = first_;
  posted_ = 0;
}

// Posting walks the addresses, typed delivery walks the dispatch records.
// Keep the same generated field index local to each traversal.
void EventCascade::EndpointTable::bind(std::size_t index, std::size_t binding) {
  (*this)[index].binding = binding;
  dispatch(index).binding = binding;
}

// Each producer slot names one field. Validate each recurring post
// independently and bound the hints by the endpoint count. Occasional
// cycle pulses are ordinary events and do not disturb this sequence.
std::size_t EventCascade::EndpointTable::animation(X3DNode *node, std::string_view field, Slot slot) {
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

// Inspect a recurring endpoint's binding without advancing the sequence
// until the post passes validation.
const EventCascade::Endpoint *EventCascade::EndpointTable::nextPost(X3DNode *node, std::string_view field) const {
  if (next_ == noIndex) return nullptr;
  const auto &entry = (*this)[next_];
  return entry.matches(node, field) ? &entry : nullptr;
}

std::size_t EventCascade::EndpointTable::takeNext(const Endpoint &entry) {
  last_ = next_;
  next_ = entry.nextPosted;
  return last_;
}

// Recurring producers usually enqueue in the same order. Remember the
// last successor rather than relying on the order of first insertion:
// an extra cycle-boundary output only disrupts its immediate neighbours.
std::size_t EventCascade::EndpointTable::intern(X3DNode *node, std::string_view field) {
  if (const auto *next = nextPost(node, field)) return takeNext(*next);
  const auto hash = std::hash<X3DNode *>{}(node) ^ std::hash<std::string_view>{}(field);
  if (slots_.empty()) slots_.resize(16);
  auto slot = slotFor(hash);
  while (slots_[slot]) {
    const auto i = slots_[slot] - 1;
    const auto &entry = (*this)[i];
    if (entry.hash == hash && entry.matches(node, field)) return remember(i);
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

std::size_t EventCascade::EndpointTable::slotFor(std::size_t hash) const {
  hash = (hash ^ (hash >> 16)) * 0x9e3779b9u;
  return (hash ^ (hash >> 16)) & (slots_.size() - 1);
}

std::size_t EventCascade::EndpointTable::vacantSlot(std::size_t hash) const {
  auto slot = slotFor(hash);
  while (slots_[slot]) slot = (slot + 1) & (slots_.size() - 1);
  return slot;
}

std::size_t EventCascade::EndpointTable::remember(std::size_t index) {
  if (last_ == noIndex) first_ = index;
  else (*this)[last_].nextPosted = index;
  last_ = index;
  next_ = (*this)[index].nextPosted;
  return index;
}

std::size_t EventCascade::FieldKeyHash::operator()(const FieldKey &key) const noexcept {
  return std::hash<const std::type_info *>{}(key.type) ^ std::hash<std::string_view>{}(key.name);
}

const FieldInfo *EventCascade::resolveEndpoint(std::size_t &index) {
  const auto &[node, name] = endpoints_[index].address;
  if (!node) return nullptr;
  const auto *type = &typeid(*node);
  const auto binding = endpoints_[index].binding;
  if (binding != noIndex && generated_[binding].builtin == type)
    return generated_[binding].field;
  // The same address may now hold an extension with per-instance fields.
  endpoints_.bind(index, noIndex);
  // Share only immutable, exact generated matches. Aliases still have to
  // intern the canonical endpoint to share its production stamp.
  if (prepareField_) {
    auto it = fieldIndexes_.find({type, name});
    if (it != fieldIndexes_.end()) {
      endpoints_.bind(index, it->second);
      return generated_[it->second].field;
    }
  }
  const auto *field = resolveReflectedField(node->fields(), name);
  if (field) {
    if (field->x3dName != name) index = endpoints_.intern(node, field->x3dName);
  } else {
    const auto author = authorFields_->authorFieldList(*node);
    if (!author->empty()) {
      auto canonical = resolveFieldAlias(*author, name);
      if (canonical != name) index = endpoints_.intern(node, canonical);
      field = findField(*node, canonical);
    }
  }
  endpoints_.bind(index, noIndex);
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
    endpoints_.bind(index, it->second);
  }
  return field;
}

std::any EventCascade::box(const AnimationValue &value) {
  return std::visit([](const auto &v) -> std::any { return v; }, value);
}

EventCascade::Delivery::Delivery(std::size_t to, std::any value, Origin from, std::any previous)
    : target(to), origin(from),
      payload(std::in_place_type<Boxed>, Boxed{std::move(value), std::move(previous)}) {}

std::size_t EventCascade::RouteEdgeHash::operator()(const RouteEdge &edge) const noexcept {
  return edge.from ^ (edge.to + 0x9e3779b97f4a7c15ULL + (edge.from << 6) + (edge.from >> 2));
}

// The stamp belongs to the logical (source, destination) edge, including
// when a callback removes and re-adds it in the same timestamp.
EventCascade::BoundRoutes EventCascade::bindRoutes(
    std::size_t from, const std::shared_ptr<const std::vector<FieldAddress>> &sinks) {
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

bool EventCascade::carriesEnumTokens(const std::any &value) {
  return value.type() == typeid(std::string) || value.type() == typeid(MFString);
}

void EventCascade::setEnumInput(X3DNode &node, const FieldInfo &field,
                                const std::string &tokens) {
  std::string normalized;
  field.setEnumString(node, normalizedEnumInput(node, field, tokens, normalized));
}

bool EventCascade::acceptsEnumString(const X3DNode &node, const FieldInfo &field,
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
  // An older version's spelling of a token (SLIP-2 for SLIP_2) reads back as
  // the current one.
  const auto input = canonicalEnumTokens(normalizedEnumInput(node, field, tokens, normalized));
  scratchField->setEnumString(*scratch, input);
  const auto parsed = scratchField->getEnumString(*scratch);
  return field.type == X3DFieldType::SFEnum
      ? !input.empty() && parsed == input
      : parseEnumTokens(parsed) == parseEnumTokens(input);
}

bool EventCascade::isInputOnly(const FieldAddress &addr) const {
  if (!addr.node) return false;
  const auto info = findEffectiveField(*addr.node, *authorFields_, addr.field);
  return info && info->access == AccessType::InputOnly;
}

// An inputOnly set_xxx beside an initializeOnly xxx of the same type replaces
// that field's value: Extrusion set_spine, ElevationGrid set_height, the
// set_coordIndex and set_index families (§13.3.4-§13.3.6, §11.4). The field
// observer then sees xxx change, which is what rebuilds the geometry.
void EventCascade::replaceInitialValue(const FieldAddress &addr, const FieldInfo &input,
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
void EventCascade::deliver(const FieldAddress &addr, const FieldInfo *info, const std::any &value,
                           const FieldWriteEffects *effects, const std::any &owner) {
  if (!addr.node) return;
  if (info) {
    if (info->set) {
      std::any retained = info->get && info->isNode() ? info->get(*addr.node) : std::any{};
      if (info->access == AccessType::InputOnly && info->type == X3DFieldType::MFNode)
        retained = editNodeList(addr, value, true, owner);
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
  const auto author = authorFields_->authorFieldList(*addr.node);
  for (const FieldInfo &info : *author) {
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
/// edit semantics apply to trimmingContour and to a NurbsSet's geometry.
/// Deliver the updated list in this cascade so the field is marked dirty and
/// its changed ROUTEs fire.
std::any EventCascade::editNodeList(const FieldAddress &addr, const std::any &value,
                                    bool publish, const std::any &owner) {
  const std::string_view name = addr.field;
  const bool add = name.starts_with("add");
  if (!add && !name.starts_with("remove")) return {};
  const std::string_view list = name.substr(add ? 3 : 6);
  const char *field;
  if (list == "Children")
    field = "children";
  else if (list == "TrimmingContour" && addr.node->nodeTypeName() == "NurbsTrimmedSurface")
    field = "trimmingContour";
  else if (list == "Geometry" && addr.node->nodeTypeName() == "NurbsSet")
    field = "geometry";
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
          Delivery{endpoints_.intern(addr.node, field), std::any{}, Origin::Seed, owner});
    return std::any(std::move(retained));
  }
  return {};
}

// A node temporarily out of the scene cannot receive pending events. Its
// timestamp guards survive if the same live instance is put back.
void EventCascade::suspendNodes(const std::unordered_set<const X3DNode *> &nodes) {
  removed_.insert(nodes.begin(), nodes.end());
  dropPending(nodes);
}

void EventCascade::dropPending(const std::unordered_set<const X3DNode *> &nodes) {
  std::erase_if(pending_, [&](const Delivery &d) {
    return nodes.contains(endpoints_[d.target].address.node);
  });
}

// The caller stops tracking these nodes, so nothing queued may still name them.
void EventCascade::forgetDispatchHistory(const std::unordered_set<const X3DNode *> &nodes) {
  if (nodes.empty()) return;
  dropPending(nodes);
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

void EventCascade::bindAuthorFields(const std::shared_ptr<DynamicFieldStore> &fields) {
  authorFields_ = fields;
}

} // namespace x3d::runtime
