#include "ProtoInterfaces.hpp"
#include "FieldTypeMatch.hpp"
#include "FieldValue.hpp"
#include "X3DProtoExpand.hpp"
#include "X3DScene.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

namespace x3d::runtime {

namespace {

std::any readSource(const FieldAddress &source, X3DFieldType type, const DynamicFieldStore &fields) {
  const auto field = findEffectiveField(*source.node, fields, source.field);
  if (!field || !field->get) return {};
  if (field->getEnumString) {
    if (type == X3DFieldType::SFString && field->type == X3DFieldType::SFEnum)
      return field->getEnumString(*source.node);
    if (type == X3DFieldType::MFString && field->type == X3DFieldType::MFEnum)
      return parseEnumTokens(field->getEnumString(*source.node));
  }
  return field->get(*source.node);
}

} // namespace

auto ProtoInterfaces::find(const X3DNode *node, const std::string &field, bool asSource) const
    -> std::optional<Field> {
  if (fields_.empty() || !node) return std::nullopt;
  auto *key = const_cast<X3DNode *>(node);
  if (const auto exact = fields_.find({key, field}); exact != fields_.end())
    return exact->second.targets.empty() ? std::nullopt : std::optional{exact->second};

  std::string_view base = field;
  if (asSource && base.ends_with("_changed")) base.remove_suffix(8);
  else if (!asSource && base.starts_with("set_")) base.remove_prefix(4);
  else return std::nullopt;
  const auto alias = fields_.find({key, std::string(base)});
  if (alias != fields_.end() && alias->second.access == AccessType::InputOutput &&
      !alias->second.targets.empty())
    return alias->second;
  return std::nullopt;
}

std::vector<FieldAddress> ProtoInterfaces::exposing(const X3DNode *node) const {
  const auto found = exposed_.find(node);
  return found == exposed_.end() ? std::vector<FieldAddress>() : found->second;
}

std::vector<FieldAddress> ProtoInterfaces::exposing(const FieldAddress &target) const {
  auto out = exposing(target.node);
  std::erase_if(out, [&](const auto &endpoint) {
    const auto &targets = fields_.at(endpoint).targets;
    return std::ranges::find(targets, target) == targets.end();
  });
  return out;
}

void ProtoInterfaces::read(const Scene &scope, X3DNode *node, const ProtoInstance &instance,
                           const DynamicFieldStore &store, const Removed &removed,
                           std::unordered_map<FieldAddress, Output> &previous) {
  const auto *fields = instance.externDeclaration ? &instance.externDeclaration->interface
      : instance.declaration ? &instance.declaration->interface : nullptr;
  if (!fields) return;
  const auto redirects = scope.protoRedirects.find(node);
  const auto owned = store.authorFields(*node);
  for (const auto &field : *fields) {
    const FieldAddress endpoint{node, field.name};
    Field iface{field.name, field.type, field.access, {}};
    bool mapped = false;
    if (redirects != scope.protoRedirects.end()) {
      if (auto found = redirects->second.find(field.name); found != redirects->second.end()) {
        mapped = true;
        for (const auto &target : found->second)
          if (target.targetNode && !removed(target.targetNode.get())) {
            const auto address = FieldAddress{target.targetNode.get(),
                resolveFieldAlias(target.targetNode.get(), store, target.targetField)};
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
    const auto [definition, inserted] = fields_.try_emplace(endpoint, std::move(iface));
    if (inserted)
      for (const auto &target : definition->second.targets) {
        auto &exposed = exposed_[target.node];
        if (std::ranges::find(exposed, endpoint) == exposed.end()) exposed.push_back(endpoint);
      }
    if (!inserted || !mapped || field.access != AccessType::OutputOnly ||
        definition->second.targets.empty())
      continue;

    Output output{field.type, definition->second.targets, {}, {}};
    for (const auto &source : output.sources)
      outputsBySource_[source].push_back(endpoint);
    if (auto old = previous.find(endpoint); old != previous.end() && old->second.type == field.type) {
      output.time = old->second.time;
      output.value = std::move(old->second.value);
    }
    outputs_.emplace(endpoint, std::move(output));
  }
}

void ProtoInterfaces::add(const Scene &scene, const X3DNode *node, const DynamicFieldStore &fields) {
  const auto found = scene.expandedSources.find(const_cast<X3DNode *>(node));
  if (found == scene.expandedSources.end()) return;
  std::unordered_map<FieldAddress, Output> none;
  read(scene, found->first, found->second, fields, [](const X3DNode *) { return false; }, none);
}

void ProtoInterfaces::index(const Scene &scene, const DynamicFieldStore &store, const Owners &attached,
                            const std::function<bool(const X3DNode *)> &removed) {
  fields_.clear();
  exposed_.clear();
  auto previous = std::exchange(outputs_, {});
  outputsBySource_.clear();
  const auto readAll = [&](const Scene &scope) {
    for (const auto &[node, instance] : scope.expandedSources)
      if (!removed(node)) read(scope, node, instance, store, removed, previous);
  };
  readAll(scene);
  for (const auto &[_, child] : scene.expandedInlineScenes)
    if (child) readAll(*child);

  // Different PROTO instances can observe one physical output. Keep the
  // declaration order within an instance and order the instances by attachment.
  std::unordered_map<const X3DNode *, std::size_t> positions;
  for (auto &[source, outputs] : outputsBySource_) {
    if (outputs.size() < 2) continue;
    if (positions.empty())
      for (const auto &[node, owner] : attached) positions.emplace(node, positions.size());
    const auto position = [&](const FieldAddress &address) {
      auto it = positions.find(address.node);
      return it == positions.end() ? positions.size() : it->second;
    };
    std::stable_sort(outputs.begin(), outputs.end(), [&](const auto &a, const auto &b) {
      return position(a) < position(b);
    });
  }
}

void ProtoInterfaces::removeNodes(const std::unordered_set<const X3DNode *> &nodes) {
  std::erase_if(fields_, [&](const auto &entry) { return nodes.contains(entry.first.node); });
  for (auto &[_, field] : fields_)
    std::erase_if(field.targets, [&](const auto &target) { return nodes.contains(target.node); });
  for (auto it = exposed_.begin(); it != exposed_.end();) {
    std::erase_if(it->second, [&](const auto &field) { return nodes.contains(field.node); });
    it = nodes.contains(it->first) || it->second.empty() ? exposed_.erase(it) : std::next(it);
  }
  std::erase_if(outputs_, [&](const auto &entry) { return nodes.contains(entry.first.node); });
  for (auto &[_, output] : outputs_)
    std::erase_if(output.sources, [&](const auto &source) { return nodes.contains(source.node); });
  for (auto it = outputsBySource_.begin(); it != outputsBySource_.end();) {
    std::erase_if(it->second, [&](const auto &output) { return nodes.contains(output.node); });
    if (nodes.contains(it->first.node) || it->second.empty())
      it = outputsBySource_.erase(it);
    else
      ++it;
  }
}

std::optional<X3DFieldType> ProtoInterfaces::outputType(const FieldAddress &output) const {
  const auto found = outputs_.find(output);
  return found == outputs_.end() ? std::nullopt : std::optional{found->second.type};
}

std::any ProtoInterfaces::outputValue(const FieldAddress &address, const DynamicFieldStore &fields) const {
  const auto found = outputs_.find(address);
  if (found == outputs_.end()) return {};
  const auto &output = found->second;
  if (output.value.has_value()) return output.value;
  if (output.sources.empty()) return fieldTypeDefault(output.type);
  auto value = readSource(output.sources.front(), output.type, fields);
  return value.has_value() ? std::move(value) : fieldTypeDefault(output.type);
}

auto ProtoInterfaces::record(const FieldAddress &source, const std::any &value, double now,
                             const DynamicFieldStore &fields,
                             const std::function<bool(const X3DNode *)> &observed)
    -> std::vector<Delivery> {
  std::vector<Delivery> deliveries;
  const auto mapped = outputsBySource_.find(source);
  if (mapped == outputsBySource_.end()) return deliveries;
  for (const auto &address : mapped->second) {
    auto &output = outputs_.at(address);
    const bool tracksTimestamp = output.sources.size() > 1 || output.time.has_value();
    const bool heard = observed(address.node);
    if (!tracksTimestamp && !heard) continue;
    // For several IS sources, retain the newest event value even if an
    // older timestamp is processed later. Equal timestamps are undefined.
    if (output.time && now <= *output.time) continue;
    auto delivered = anyMatchesFieldType(value, output.type)
        ? value : readSource(source, output.type, fields);
    if (tracksTimestamp) {
      output.time = now;
      output.value = delivered;
    }
    if (heard) deliveries.push_back({address, output.type, std::move(delivered)});
  }
  return deliveries;
}

} // namespace x3d::runtime
