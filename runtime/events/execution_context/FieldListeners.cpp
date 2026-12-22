#include "FieldListeners.hpp"

#include <algorithm>

namespace x3d::runtime {

namespace {

// Copy-on-write: a dispatch in progress holds a snapshot (a second
// reference), and only then does a registration copy the list. Otherwise
// it is changed in place, so registering n listeners costs O(n), not O(n^2).
template <class T> T &writable(std::shared_ptr<T> &p) {
  if (p.use_count() > 1) p = std::make_shared<T>(*p);
  return *p;
}

} // namespace

auto FieldListeners::add(const X3DNode *owner, Listener fn) -> Id {
  const Id id = nextId_++;
  writable(global_).push_back({id, owner, std::move(fn)});
  index_[id] = {Kind::Global, owner};
  return id;
}

auto FieldListeners::addNode(const X3DNode *node, Listener fn) -> Id {
  const Id id = nextId_++;
  writable(nodes_)[node].push_back({id, std::move(fn)});
  index_[id] = {Kind::Node, node};
  return id;
}

auto FieldListeners::addField(const X3DNode *node, std::string field, Listener fn, bool protoOutput) -> Id {
  const Id id = nextId_++;
  writable(fields_)[node].push_back({id, std::move(field), std::move(fn), protoOutput});
  index_[id] = {Kind::Field, node};
  return id;
}

auto FieldListeners::addDetach(DetachListener fn) -> Id {
  const Id id = nextId_++;
  writable(detach_).push_back({id, std::move(fn)});
  index_[id] = {Kind::Detach, nullptr};
  return id;
}

bool FieldListeners::remove(Id id) {
  auto it = index_.find(id);
  if (it == index_.end()) return false;
  const auto kind = it->second.first;
  const X3DNode *const node = it->second.second;
  index_.erase(it);
  ++removals_;
  const auto drop = [id](auto &list) { std::erase_if(list, [id](const auto &e) { return e.id == id; }); };
  const auto dropFrom = [&](auto &map) {
    if (auto f = map.find(node); f != map.end()) { drop(f->second); if (f->second.empty()) map.erase(f); }
  };
  switch (kind) {
  case Kind::Global: drop(writable(global_)); break;
  case Kind::Node: dropFrom(writable(nodes_)); break;
  case Kind::Field: dropFrom(writable(fields_)); break;
  case Kind::Detach: drop(writable(detach_)); break;
  }
  return true;
}

void FieldListeners::removeOwned(const X3DNode *owner) {
  ++removals_;
  const auto owned = [owner](const Global &e) { return e.owner == owner; };
  if (owner && std::any_of(global_->begin(), global_->end(), owned)) {
    auto &list = writable(global_);
    for (const auto &e : list) if (e.owner == owner) index_.erase(e.id);
    std::erase_if(list, owned);
  }
  if (auto f = nodes_->find(owner); f != nodes_->end()) {
    for (const auto &e : f->second) index_.erase(e.id);
    writable(nodes_).erase(owner);
  }
  if (auto f = fields_->find(owner); f != fields_->end()) {
    for (const auto &e : f->second) index_.erase(e.id);
    writable(fields_).erase(owner);
  }
}

void FieldListeners::retargetFields(
    const X3DNode *from, const std::function<const X3DNode *(std::string &, bool &)> &target) {
  auto &fields = writable(fields_);
  auto previous = fields.extract(from);
  if (previous.empty()) return;
  for (auto &listener : previous.mapped()) {
    const auto *node = target(listener.field, listener.protoOutput);
    if (!node) {
      index_.erase(listener.id);
      continue;
    }
    index_.at(listener.id).second = node;
    fields[node].push_back(std::move(listener));
  }
}

void FieldListeners::notifyDetached(const X3DNode *node) const {
  if (detach_->empty()) return;
  const auto listeners = detach_;
  for (const auto &l : *listeners) l.fn(node);
}

FieldListeners::Dispatch::Dispatch(const FieldListeners &listeners, bool nodeLive)
    : listeners_(listeners), global_(listeners.global_), removals_(listeners.removals_) {
  if (nodeLive && !listeners.nodes_->empty()) nodes_ = listeners.nodes_;
  if (nodeLive && !listeners.fields_->empty()) fields_ = listeners.fields_;
}

void FieldListeners::Dispatch::deliver(const X3DExecutionContext::FieldEvent &event,
                                       const std::unordered_set<const X3DNode *> &removed) const {
  const auto &a = event.address;
  for (const auto &l : *global_)
    if ((!l.owner || !removed.count(l.owner)) && live(l.id)) l.fn(event);
  if (nodes_)
    if (auto found = nodes_->find(a.node); found != nodes_->end())
      for (const auto &l : found->second)
        if (live(l.id)) l.fn(event);
  if (fields_)
    if (auto found = fields_->find(a.node); found != fields_->end())
      for (const auto &o : found->second)
        if (!o.protoOutput && o.field == a.field && live(o.id)) o.fn(event);
}

void FieldListeners::Dispatch::deliverOutput(const X3DExecutionContext::FieldEvent &event) const {
  for (const auto &o : fields_->at(event.address.node))
    if (o.protoOutput && o.field == event.address.field && live(o.id)) o.fn(event);
}

} // namespace x3d::runtime
