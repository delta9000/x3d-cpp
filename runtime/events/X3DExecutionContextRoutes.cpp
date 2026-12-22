// ROUTE endpoints, PROTO redirects and field listeners.

#include "execution_context/X3DExecutionContextDetail.hpp"
#include "FieldTypeMatch.hpp"
#include "FieldValue.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DScene.hpp"
#include "x3d/nodes/StaticGroup.hpp"

#include <algorithm>
#include <stdexcept>
#include <unordered_map>

namespace x3d::runtime {

const EventGraph &X3DExecutionContext::graph() const { return graph_; }

void X3DExecutionContext::removeRoute(const FieldAddress &from, const FieldAddress &to) {
  graph_.removeRoute(canonical(from), canonical(to));
}

void X3DExecutionContext::clearRoutes() { graph_.clear(); }

FieldAddress X3DExecutionContext::canonical(const FieldAddress &a) const {
  return FieldAddress{a.node, resolveFieldAlias(a.node, *authorFields_, a.field)};
}

void X3DExecutionContext::addRoute(const FieldAddress &from, const FieldAddress &to) {
  addRoute(from, to, nullptr, nullptr);
}

void X3DExecutionContext::addRoute(const FieldAddress &from, const FieldAddress &to,
                                   const std::shared_ptr<X3DNode> &fromOwner,
                                   const std::shared_ptr<X3DNode> &toOwner) {
  clearDeadLoose(from.node);
  clearDeadLoose(to.node);
  if (removedNode(from.node) || removedNode(to.node) ||
      isStaticDescendant(from.node) || isStaticDescendant(to.node)) return;
  for (const auto &[node, owner] : {std::pair{from.node, &fromOwner}, std::pair{to.node, &toOwner}})
    if (node && *owner && owner->get() == node && !sceneNodes_.count(node))
      cascade_.loose_[node] = *owner;
  graph_.addRoute(canonical(from), canonical(to));
}

void X3DExecutionContext::clearDeadLoose(const X3DNode *node) {
  if (cascade_.loose_.empty()) return;
  if (auto loose = cascade_.loose_.find(node); loose != cascade_.loose_.end() && loose->second.expired()) {
    graph_.removeNodes({node});
    cascade_.forgetDispatchHistory({node});
    cascade_.loose_.erase(loose);
  }
}

bool X3DExecutionContext::removedNode(const X3DNode *node) {
  if (cascade_.loose_.empty() && retiringBindingSources_.empty() && cascade_.removed_.empty())
    return false;
  clearDeadLoose(node);
  if (retiringBindingSources_.contains(node)) return true;
  if (!cascade_.removed_.count(node)) return false;
  // A new node at a destroyed parked node's address starts clean, even
  // before the amortized purge reaches that entry.
  if (auto parked = state_->parkedRoutes_.find(node);
      parked != state_->parkedRoutes_.end() && parked->second.expired()) {
    graph_.removeNodes({node});
    cascade_.forgetDispatchHistory({node});
    state_->parkedRoutes_.erase(parked);
    cascade_.removed_.erase(node);
    return false;
  }
  return true;
}

void X3DExecutionContext::purgeParkedRoutes() {
  constexpr std::size_t kParkedPurgeMin = 64;
  // Amortized past kParkedPurgeMin entries: scan once the parked set has
  // doubled since the last scan, so a host that retains many removed nodes
  // does not pay for them on every edit. removedNode() and attachNode() clear
  // a destroyed entry whose address is reused before that.
  if (cascade_.loose_.size() < kParkedPurgeMin || cascade_.loose_.size() >= state_->loosePurgeAt_) {
    std::unordered_set<const X3DNode *> deadLoose;
    for (const auto &[node, ref] : cascade_.loose_)
      if (ref.expired()) deadLoose.insert(node);
    if (!deadLoose.empty()) {
      graph_.removeNodes(deadLoose);
      cascade_.forgetDispatchHistory(deadLoose);
    }
    for (const X3DNode *n : deadLoose) cascade_.loose_.erase(n);
    state_->loosePurgeAt_ = std::max<std::size_t>(kParkedPurgeMin, 2 * cascade_.loose_.size());
  }
  if (state_->parkedRoutes_.size() >= kParkedPurgeMin &&
      state_->parkedRoutes_.size() < state_->parkedPurgeAt_) return;
  std::unordered_set<const X3DNode *> dead;
  for (const auto &[node, ref] : state_->parkedRoutes_)
    if (ref.expired()) dead.insert(node);
  if (dead.empty()) {
    state_->parkedPurgeAt_ = std::max<std::size_t>(kParkedPurgeMin, 2 * state_->parkedRoutes_.size());
    return;
  }
  graph_.removeNodes(dead);
  cascade_.forgetDispatchHistory(dead);
  for (const X3DNode *n : dead) {
    state_->parkedRoutes_.erase(n);
    cascade_.removed_.erase(n);
  }
  state_->parkedPurgeAt_ = std::max<std::size_t>(kParkedPurgeMin, 2 * state_->parkedRoutes_.size());
}

void X3DExecutionContext::attachResolvedExterns(
    Scene &scene, const std::vector<ExternProtoSplice> &splices, std::size_t firstBodyRoute) {
  if (splices.empty()) return;
  std::unordered_map<const X3DNode *, X3DNode *> replacements;
  std::unordered_set<const X3DNode *> retired;
  for (const auto &splice : splices) {
    replacements.emplace(splice.placeholder.get(), splice.primary.get());
    retired.insert(splice.placeholder.get());
    state_->identity_.replace(splice.placeholder.get(), splice.primary);
  }
  // The resolved instances are in the scene before their live routes and
  // observers are spliced. Index them so the splice can resolve public names.
  indexProtoInterfaces(scene);
  const auto endpoints = [&](const FieldAddress &address, bool asSource) -> std::vector<FieldAddress> {
    auto entry = replacements.find(address.node);
    if (entry == replacements.end()) return {address};
    auto *node = entry->second;
    const auto declared = findEffectiveField(*address.node, *authorFields_, address.field);
    if (!declared) return {};
    std::vector<FieldAddress> targets{{node, address.field}};
    if (const auto field = protoInterfaceField(node, address.field, asSource))
      targets = field->targets;
    std::erase_if(targets, [&](const FieldAddress &target) {
      const auto endpoint = canonical(target);
      const auto reflected = findEffectiveField(*endpoint.node, *authorFields_, endpoint.field);
      return !reflected || !sameWireType(declared->type, reflected->type);
    });
    return targets;
  };
  std::vector<std::pair<FieldAddress, FieldAddress>> routes;
  graph_.forEachRoute([&](const FieldAddress &from, const FieldAddress &to) {
    if (!retired.contains(from.node) && !retired.contains(to.node)) return;
    for (const auto &source : endpoints(from, true))
      for (const auto &sink : endpoints(to, false))
        routes.emplace_back(source, sink);
  });
  // Hoisted Inline ROUTEs also retain their endpoints for unload and later
  // scene builds. Rebase those records along with the live event graph.
  std::unordered_map<const X3DNode *, std::shared_ptr<X3DNode>> owners;
  std::unordered_set<Scene *> scopes{&scene};
  for (const auto &[_, child] : scene.expandedInlineScenes)
    if (child) scopes.insert(child.get());
  for (const auto &splice : splices) {
    owners.emplace(splice.primary.get(), splice.primary);
    for (const auto *scope : scopes) {
      auto found = scope->protoRedirects.find(splice.primary.get());
      if (found == scope->protoRedirects.end()) continue;
      for (const auto &[_, targets] : found->second)
        for (const auto &target : targets)
          if (target.targetNode) owners.emplace(target.targetNode.get(), target.targetNode);
    }
  }
  const auto remapRoutes = [&](std::vector<ResolvedProtoRoute> &records) {
    if (!std::ranges::any_of(records, [&](const auto &route) {
          return retired.contains(route.from.get()) || retired.contains(route.to.get());
        })) return;
    auto previous = std::exchange(records, {});
    for (auto &route : previous) {
      if (!retired.contains(route.from.get()) && !retired.contains(route.to.get())) {
        records.push_back(std::move(route));
        continue;
      }
      for (const auto &from : endpoints({route.from.get(), route.fromField}, true))
        for (const auto &to : endpoints({route.to.get(), route.toField}, false))
          records.push_back({from.node == route.from.get() ? route.from : owners.at(from.node), from.field,
                             to.node == route.to.get() ? route.to : owners.at(to.node), to.field});
    }
  };
  std::vector<ResolvedProtoRoute> newBodyRoutes(scene.resolvedProtoRoutes.begin() + firstBodyRoute,
                                                scene.resolvedProtoRoutes.end());
  remapRoutes(newBodyRoutes);
  for (auto *scope : scopes) {
    remapRoutes(scope->resolvedInlineRoutes);
    remapRoutes(scope->resolvedProtoRoutes);
    for (auto &[_, fields] : scope->protoRedirects) {
      for (auto &[_, targets] : fields) {
        if (!std::ranges::any_of(targets, [&](const auto &target) {
              return retired.contains(target.targetNode.get());
            })) continue;
        auto previous = std::exchange(targets, {});
        for (auto &target : previous) {
          if (!retired.contains(target.targetNode.get())) {
            targets.push_back(std::move(target));
            continue;
          }
          const auto field = findEffectiveField(*target.targetNode, *authorFields_, target.targetField);
          if (!field) continue;
          for (const auto &resolved : endpoints({target.targetNode.get(), target.targetField},
                                                field->access != AccessType::InputOnly))
            targets.push_back({owners.at(resolved.node), resolved.field});
        }
      }
    }
  }
  for (const auto &splice : splices)
    state_->fieldListeners_.retargetFields(splice.placeholder.get(),
        [&](std::string &field, bool &protoOutput) -> const X3DNode * {
          if (const auto iface = protoInterfaceField(splice.primary.get(), field, true);
              iface && iface->access == AccessType::OutputOnly) {
            field = iface->name;
            protoOutput = true;
            return splice.primary.get();
          }
          const auto targets = endpoints({splice.placeholder.get(), field}, true);
          if (targets.empty()) return nullptr;
          const auto target = canonical(targets.front());
          field = target.field;
          return target.node;
        });
  const auto previousNodes = sceneNodes_;
  detachNodes(retired);
  refreshSceneTopology(scene);
  std::vector<X3DNode *> added;
  for (const auto &[node, owner] : attachedOwners_)
    if (!previousNodes.contains(node) && sceneNodes_.contains(node))
      added.push_back(const_cast<X3DNode *>(node));
  for (auto *node : added) attachNode(node);
  for (const auto &[from, to] : routes) addRoute(from, to);
  for (const auto &route : newBodyRoutes) {
    addRoute({route.from.get(), route.fromField}, {route.to.get(), route.toField});
  }
  markSceneTopologyChanged();
}

auto X3DExecutionContext::routeEndpoint(X3DNode &node, const std::string &field, bool asSource) const
    -> std::optional<ProtoInterfaceField> {
  if (isStaticDescendant(&node)) return std::nullopt;
  if (auto iface = protoInterfaceField(&node, field, asSource)) return iface;
  const auto canonical = resolveFieldAlias(&node, *authorFields_, field);
  if (canonical == "children" && dynamic_cast<const nodes::StaticGroup *>(&node)) return std::nullopt;
  if (auto info = findEffectiveField(node, *authorFields_, canonical))
    return ProtoInterfaceField{info->x3dName, info->type, info->access, {{&node, info->x3dName}}};
  return std::nullopt;
}

auto X3DExecutionContext::protoInterfaceField(const X3DNode *node, const std::string &field,
                                              bool asSource) const
    -> std::optional<ProtoInterfaceField> {
  if (protoInterfaces_.empty() || !node) return std::nullopt;
  auto *key = const_cast<X3DNode *>(node);
  if (const auto exact = protoInterfaces_.find({key, field}); exact != protoInterfaces_.end())
    return exact->second.targets.empty() ? std::nullopt : std::optional{exact->second};

  std::string_view base = field;
  if (asSource && base.ends_with("_changed")) base.remove_suffix(8);
  else if (!asSource && base.starts_with("set_")) base.remove_prefix(4);
  else return std::nullopt;
  const auto alias = protoInterfaces_.find({key, std::string(base)});
  if (alias != protoInterfaces_.end() && alias->second.access == AccessType::InputOutput &&
      !alias->second.targets.empty())
    return alias->second;
  return std::nullopt;
}

void X3DExecutionContext::indexProtoInterfaces(const Scene &scene) {
  protoInterfaces_.clear();
  auto previous = std::exchange(protoOutputs_, {});
  protoOutputsBySource_.clear();
  const auto index = [&](const Scene &scope) {
    for (const auto &[node, instance] : scope.expandedSources) {
      const auto *fields = instance.externDeclaration ? &instance.externDeclaration->interface
          : instance.declaration ? &instance.declaration->interface : nullptr;
      if (!fields || removedNode(node)) continue;
      const auto redirects = scope.protoRedirects.find(node);
      const auto owned = authorFields_->authorFields(*node);
      for (const auto &field : *fields) {
        const FieldAddress endpoint{node, field.name};
        ProtoInterfaceField iface{field.name, field.type, field.access, {}};
        bool mapped = false;
        if (redirects != scope.protoRedirects.end()) {
          if (auto found = redirects->second.find(field.name); found != redirects->second.end()) {
            mapped = true;
            for (const auto &target : found->second)
              if (target.targetNode && !removedNode(target.targetNode.get())) {
                const auto address = canonical({target.targetNode.get(), target.targetField});
                if (std::ranges::find(iface.targets, address) == iface.targets.end())
                  iface.targets.push_back(address);
              }
          }
        }
        if (!mapped && std::ranges::any_of(owned, [&](const auto &info) {
              return info.x3dName == field.name && info.access == field.access &&
                     sameWireType(info.type, field.type);
            }))
          iface.targets.push_back(endpoint);
        const auto [definition, inserted] = protoInterfaces_.try_emplace(endpoint, std::move(iface));
        if (!inserted || !mapped || field.access != AccessType::OutputOnly ||
            definition->second.targets.empty())
          continue;

        ProtoOutput output{field.type, definition->second.targets, {}, {}};
        for (const auto &source : output.sources)
          protoOutputsBySource_[source].push_back(endpoint);
        if (auto old = previous.find(endpoint); old != previous.end() && old->second.type == field.type) {
          output.time = old->second.time;
          output.value = std::move(old->second.value);
        }
        protoOutputs_.emplace(endpoint, std::move(output));
      }
    }
  };
  index(scene);
  for (const auto &[_, child] : scene.expandedInlineScenes)
    if (child) index(*child);

  // Different PROTO instances can observe one physical output. Keep the
  // declaration order within an instance and order the instances by attachment.
  std::unordered_map<const X3DNode *, std::size_t> positions;
  for (auto &[source, outputs] : protoOutputsBySource_) {
    if (outputs.size() < 2) continue;
    if (positions.empty())
      for (const auto &[node, owner] : attachedOwners_) positions.emplace(node, positions.size());
    const auto position = [&](const FieldAddress &address) {
      auto it = positions.find(address.node);
      return it == positions.end() ? positions.size() : it->second;
    };
    std::stable_sort(outputs.begin(), outputs.end(), [&](const auto &a, const auto &b) {
      return position(a) < position(b);
    });
  }
}

std::any X3DExecutionContext::readProtoOutputSource(const FieldAddress &source, X3DFieldType type) const {
  const auto field = findEffectiveField(*source.node, *authorFields_, source.field);
  if (!field || !field->get) return {};
  if (field->getEnumString) {
    if (type == X3DFieldType::SFString && field->type == X3DFieldType::SFEnum)
      return field->getEnumString(*source.node);
    if (type == X3DFieldType::MFString && field->type == X3DFieldType::MFEnum)
      return parseEnumTokens(field->getEnumString(*source.node));
  }
  return field->get(*source.node);
}

std::optional<FieldInfo> X3DExecutionContext::protoOutputField(
    const X3DNode &node, const std::string &field) const {
  const FieldAddress address{const_cast<X3DNode *>(&node), field};
  const auto state = protoOutputs_.find(address);
  if (state == protoOutputs_.end()) return std::nullopt;
  FieldInfo info{};
  info.x3dName = field;
  info.type = state->second.type;
  info.access = AccessType::OutputOnly;
  info.get = [this, address](const X3DNode &) -> std::any {
    const auto found = protoOutputs_.find(address);
    if (found == protoOutputs_.end()) return {};
    const auto &output = found->second;
    if (output.value.has_value()) return output.value;
    if (output.sources.empty()) return fieldTypeDefault(output.type);
    auto value = readProtoOutputSource(output.sources.front(), output.type);
    return value.has_value() ? std::move(value) : fieldTypeDefault(output.type);
  };
  return info;
}

std::optional<FieldInfo> X3DExecutionContext::protoFieldInfo(
    const X3DNode &node, const std::string &field) const {
  if (auto output = protoOutputField(node, field)) return output;
  auto iface = protoInterfaceField(&node, field, false);
  if (!iface) iface = protoInterfaceField(&node, field, true);
  if (!iface) return std::nullopt;
  if (auto output = protoOutputField(node, iface->name)) return output;
  const auto &target = iface->targets.front();
  auto info = findEffectiveField(*target.node, *authorFields_, target.field);
  if (!info) return std::nullopt;
  info->x3dName = iface->name;
  info->access = iface->access;
  info->view = nullptr;
  if (iface->access == AccessType::InputOnly) {
    info->get = nullptr;
    info->getEnumString = nullptr;
  } else {
    if (info->get)
      info->get = [get = info->get, at = target.node](const X3DNode &) { return get(*at); };
    if (info->getEnumString)
      info->getEnumString = [get = info->getEnumString, at = target.node](const X3DNode &) { return get(*at); };
  }
  // Consumers check the capabilities in this descriptor and send writes
  // through the execution context, which delivers to every target.
  if (info->set)
    info->set = [set = info->set, at = target.node](X3DNode &, const std::any &value) { set(*at, value); };
  if (info->setEnumString)
    info->setEnumString = [set = info->setEnumString, at = target.node](X3DNode &, const std::string &value) {
      set(*at, value);
    };
  return info;
}

const FieldInfo *X3DExecutionContext::FieldEvent::info() const {
  resolve();
  return info_;
}

X3DFieldType X3DExecutionContext::FieldEvent::type() const {
  resolve();
  return type_;
}

AccessType X3DExecutionContext::FieldEvent::access() const {
  resolve();
  return access_;
}

std::optional<FieldValue> X3DExecutionContext::FieldEvent::fieldValue() const {
  return FieldValue::fromAny(type(), value);
}

X3DExecutionContext::FieldEvent::operator const FieldAddress &() const { return address; }

X3DExecutionContext::FieldEvent::FieldEvent(
    const FieldAddress &a, const std::any &v, double t, std::uint64_t n, const DynamicFieldStore *author)
    : address(a), node(a.node), field(a.field), value(v), time(t), turn(n), author_(author) {}

X3DExecutionContext::FieldEvent::FieldEvent(
    const FieldAddress &a, const std::any &v, double t, std::uint64_t n, X3DFieldType type)
    : address(a), node(a.node), field(a.field), value(v), time(t), turn(n), author_(nullptr),
      resolved_(true), type_(type), access_(AccessType::OutputOnly) {}

X3DExecutionContext::ListenerId X3DExecutionContext::addFieldWriteListener(FieldListener l) {
  return addFieldWriteListener(nullptr, std::move(l));
}

void X3DExecutionContext::FieldEvent::resolve() const {
  if (resolved_) return;
  resolved_ = true;
  if (!node) return;
  if ((info_ = findField(*node, field))) {
    type_ = info_->type;
    access_ = info_->access;
    return;
  }
  if (author_)
    for (const auto &f : author_->authorFields(*node))
      if (f.x3dName == field) { type_ = f.type; access_ = f.access; return; }
}

auto X3DExecutionContext::addFieldWriteListener(const X3DNode *owner, FieldListener l) -> ListenerId {
  return state_->fieldListeners_.add(owner, std::move(l));
}

auto X3DExecutionContext::addNodeFieldWriteListener(const X3DNode *node, FieldListener l) -> ListenerId {
  return state_->fieldListeners_.addNode(node, std::move(l));
}

auto X3DExecutionContext::observe(const X3DNode *node, std::string_view field, FieldListener l) -> ListenerId {
  if (!node || !l) throw std::invalid_argument("observe needs a node and a callback");
  std::string canonical = resolveFieldAlias(node, *authorFields_, std::string(field));
  if (protoOutputField(*node, canonical))
    return state_->fieldListeners_.addField(node, std::move(canonical), std::move(l), true);
  // An inputOutput interface observes the first connected body field.
  if (const auto iface = protoInterfaceField(node, std::string(field), true)) {
    if (iface->access != AccessType::InputOutput && iface->access != AccessType::OutputOnly)
      throw std::invalid_argument("observe needs a readable field: " + iface->name);
    node = iface->targets.front().node;
    canonical = resolveFieldAlias(node, *authorFields_, iface->targets.front().field);
  }
  bool found = false;
  for (const auto &info : effectiveFields(*node, *authorFields_)) {
    if (info.x3dName != canonical) continue;
    if ((info.access != AccessType::InputOutput && info.access != AccessType::OutputOnly) ||
        !info.get)
      throw std::invalid_argument("observe needs a readable field: " + canonical);
    found = true;
    break;
  }
  if (!found) throw std::invalid_argument("observe: unknown field " + canonical);
  return state_->fieldListeners_.addField(node, std::move(canonical), std::move(l), false);
}

bool X3DExecutionContext::removeListener(ListenerId id) { return state_->fieldListeners_.remove(id); }

void X3DExecutionContext::removeFieldWriteListeners(const X3DNode *owner) {
  state_->fieldListeners_.removeOwned(owner);
}

auto X3DExecutionContext::addNodeDetachListener(NodeDetachListener fn) -> ListenerId {
  return state_->fieldListeners_.addDetach(std::move(fn));
}

void X3DExecutionContext::notifyFieldListeners(const FieldAddress &a, const std::any &value) {
  const bool nodeLive = a.node && !cascade_.removed_.count(a.node);
  const FieldListeners::Dispatch dispatch(state_->fieldListeners_, nodeLive);
  struct ProtoDelivery { FieldAddress address; X3DFieldType type; std::any value; };
  std::vector<ProtoDelivery> outputs;
  if (nodeLive && !protoOutputsBySource_.empty())
    if (const auto mapped = protoOutputsBySource_.find(a); mapped != protoOutputsBySource_.end())
      for (const auto &address : mapped->second) {
        auto &output = protoOutputs_.at(address);
        const bool tracksTimestamp = output.sources.size() > 1 || output.time.has_value();
        const bool observed = dispatch.observes(address.node);
        if (!tracksTimestamp && !observed) continue;
        // For several IS sources, retain the newest event value even if an
        // older timestamp is processed later. Equal timestamps are undefined.
        if (output.time && now_ <= *output.time) continue;
        auto delivered = anyMatchesFieldType(value, output.type)
            ? value : readProtoOutputSource(a, output.type);
        if (tracksTimestamp) {
          output.time = now_;
          output.value = delivered;
        }
        if (observed)
          outputs.push_back({address, output.type, std::move(delivered)});
      }
  if (dispatch.empty()) return;
  dispatch.deliver(FieldEvent(a, value, now_, tickGeneration_, authorFields_.get()), cascade_.removed_);
  for (const auto &output : outputs)
    dispatch.deliverOutput(FieldEvent(output.address, output.value, now_, tickGeneration_, output.type));
}

} // namespace x3d::runtime
