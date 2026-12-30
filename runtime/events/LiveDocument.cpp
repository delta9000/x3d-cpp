#include "LiveDocument.hpp"

#include "DynamicField.hpp"
#include "FieldRead.hpp"
#include "FieldValueIO.hpp"
#include "RecursionLimits.hpp"
#include "SceneNames.hpp"
#include "VersionHeader.hpp"
#include "X3DExecutionContext.hpp"
#include "X3DVersionFit.hpp"
#include "XmlWriter.hpp"
#include "x3d/nodes/X3DNodeFactory.hpp"

#include <algorithm>
#include <set>
#include <stdexcept>
#include <tuple>

namespace x3d::runtime {
namespace {

const Scene &scopeOf(AuthoredScene &authored, const Scene &scene, const std::shared_ptr<X3DNode> &at) {
  if (at && !scene.expandedInlineScenes.empty())
    if (const auto *mount = authored.mountOf(at.get()))
      if (const auto child = scene.expandedInlineScenes.find(mount);
          child != scene.expandedInlineScenes.end() && child->second)
        return *child->second;
  return scene;
}

// The fewest characters a writer needs for the value.
std::size_t leastBytes(const X3DNode &node, const FieldInfo &field) {
  const auto numbers = [&](auto type, std::size_t each) -> std::size_t {
    const FieldRef<decltype(type)> value(node, field);
    return value ? value->size() * each * 2 : 0; // a digit and a space
  };
  switch (field.type) {
  case X3DFieldType::SFString: {
    const FieldRef<SFString> value(node, field);
    return value ? value->size() : 0;
  }
  case X3DFieldType::MFString: {
    const FieldRef<MFString> value(node, field);
    std::size_t bytes = 0;
    if (value)
      for (const auto &text : *value) bytes += text.size() + 2;
    return bytes;
  }
  case X3DFieldType::MFFloat: return numbers(MFFloat{}, 1);
  case X3DFieldType::MFDouble: return numbers(MFDouble{}, 1);
  case X3DFieldType::MFInt32: return numbers(MFInt32{}, 1);
  case X3DFieldType::MFVec2f: return numbers(MFVec2f{}, 2);
  case X3DFieldType::MFVec3f: return numbers(MFVec3f{}, 3);
  case X3DFieldType::MFVec3d: return numbers(MFVec3d{}, 3);
  case X3DFieldType::MFVec4f: return numbers(MFVec4f{}, 4);
  case X3DFieldType::MFColor: return numbers(MFColor{}, 3);
  case X3DFieldType::MFColorRGBA: return numbers(MFColorRGBA{}, 4);
  case X3DFieldType::MFRotation: return numbers(MFRotation{}, 4);
  default: return 0;
  }
}

// Calls fn for each PROTO instance that a declaration makes from another
// declaration than those written inside it.
template <class Fn> class DeclaredInstances {
public:
  DeclaredInstances(Fn &fn) : fn_(fn) {}

  void visit(ProtoDeclaration &declaration) {
    const auto outer = inner_;
    const auto enter = [&](const ProtoBodyStatement &statement) {
      if (statement.proto) inner_.insert(statement.proto.get());
      if (statement.externProto) inner_.insert(statement.externProto.get());
      if (statement.proto) nested_.push_back(statement.proto.get());
    };
    const auto first = nested_.size();
    for (const auto &statement : declaration.body.statements) enter(statement);
    for (const auto &[_, statements] : declaration.body.nodeStatements) std::ranges::for_each(statements, enter);
    for (const auto &field : declaration.interface)
      for (const auto &node : field.nodeDefault) below(node);
    for (const auto &node : declaration.body.nodes) below(node);
    for (auto &nested : declaration.body.nestedInstances) one(nested);
    for (std::size_t i = first; i < nested_.size(); ++i)
      if (seen_.insert(nested_[i]).second) visit(*nested_[i]);
    nested_.resize(first);
    inner_ = outer;
  }

private:
  void one(ProtoInstance &instance) {
    const void *declaration = instance.externDeclaration ? static_cast<const void *>(instance.externDeclaration.get())
                                                         : instance.declaration.get();
    if (declaration && !inner_.contains(declaration)) fn_(instance);
    for (const auto &value : instance.fieldValues)
      for (const auto &node : value.nodeValue) below(node);
  }
  void below(const std::shared_ptr<X3DNode> &root) {
    std::vector<std::shared_ptr<X3DNode>> pending{root};
    while (!pending.empty()) {
      const auto node = std::move(pending.back());
      pending.pop_back();
      if (!node || !seen_.insert(node.get()).second) continue;
      if (auto *waiting = dynamic_cast<ProtoInstanceTemplate *>(node.get())) one(waiting->instance);
      forEachChildNode(*node, [&](const FieldInfo &, const std::shared_ptr<X3DNode> &child) { pending.push_back(child); });
    }
  }

  Fn &fn_;
  std::unordered_set<const void *> inner_, seen_;
  std::vector<ProtoDeclaration *> nested_;
};

} // namespace

LiveDocument::LiveDocument(X3DExecutionContext &ctx, const X3DDocument &source, const std::shared_ptr<X3DNode> &at,
                           std::size_t maxBytes)
    : ctx_(ctx), source_(source), scope_([&]() -> const Scene & {
        AuthoredScene authored(ctx, source.scene);
        return scopeOf(authored, source.scene, at);
      }()),
      at_(at), authored_(ctx, source.scene), room_(maxBytes) {
  if (at && authored_.bodyOf(at.get()))
    throw std::invalid_argument("the node belongs to the body of a PROTO instance");
  const Scene &scene = source.scene;
  out_.version = source.version;
  out_.versionDeclared = source.versionDeclared;
  out_.profile = source.profile;
  out_.profileRaw = source.profileRaw;
  out_.head = source.head;
  if (at) out_.head.meta.clear(); // they describe the whole world
  out_.scene.authorFields = scene.authorFields;
  out_.scene.hasNormalizedUnitValues = scene.hasNormalizedUnitValues;
  units_ = std::ranges::any_of(source.head.units, [](const Unit &unit) { return unit.conversionFactor != 1.0; });
  if (units_) out_.scene.authoredScalarFields = scope_.authoredScalarFields;

  try {
    if (at) out_.scene.rootNodes = {at};
    else out_.scene.rootNodes = scene.rootNodes;
    for (const auto &root : out_.scene.rootNodes) collect(root, 0);
    if (!at)
      for (const auto &instance : scene.protoInstances) // made through the API, in no node slot
        if (!instance.expanded && !instance.hasPlacementTemplate()) out_.scene.protoInstances.push_back(instance);
    for (auto &instance : out_.scene.protoInstances) collectInstance(instance, 0);
    nameNodes();
    addStatements();
    addRoutes();
    addWaitingRoutes();
    addDeclarations();
    raiseVersion();
  } catch (...) {
    for (const auto &[node, name] : oldNames_) node->setDEF(name);
    for (const auto &[text, title] : oldTitles_) *text = title;
    throw;
  }
}

LiveDocument::~LiveDocument() {
  for (const auto &[node, name] : oldNames_) node->setDEF(name);
  for (const auto &[text, title] : oldTitles_) *text = title;
}

// Edits and Scripts can bring content newer than the version that the file
// declares. A later minor version takes everything that an earlier one does;
// 4.0 changes what 3.x content means, so a 3.x document stays 3.x.
void LiveDocument::raiseVersion() {
  const auto declared = parseX3DVersion(out_.version);
  if (!declared) return;
  version_fit_detail::Collector newer{*declared, {}, {}, {}};
  std::unordered_map<std::string, std::shared_ptr<X3DNode>> defaults;
  std::unordered_map<std::string_view, const X3DNode *> byName;
  for (const auto &node : nodes_) {
    const auto name = nameOf_.find(node.get());
    if (name != nameOf_.end()) byName.emplace(name->second, node.get());
    // A PROTO instance is written by its interface.
    if (out_.scene.expandedSources.contains(node.get())) continue;
    newer.own(*node, [&](const FieldInfo &field) {
      if (!field.isReadable() || field.access == AccessType::OutputOnly) return false;
      if (out_.scene.authoredScalarFields.contains(node, field.x3dName) ||
          codec::defaultVariesByVersion(*node, field.x3dName))
        return true;
      auto &fresh = defaults[node->nodeTypeName()];
      if (!fresh) fresh = nodes::X3DNodeFactory::create(node->nodeTypeName());
      if (!fresh) return true;
      if (field.isEnum()) return field.getEnumString && field.getEnumString(*node) != field.getEnumString(*fresh);
      return codec::formatValue(field.type, field.get(*node)) != codec::formatValue(field.type, field.get(*fresh));
    });
  }
  for (const auto &route : out_.scene.routes) {
    const auto end = [&](const std::string &name, const std::string &field) {
      if (const auto node = byName.find(name); node != byName.end())
        newer.endpoint(*node->second, field, ctx_.authorFields());
    };
    end(route.fromNode, route.fromField);
    end(route.toNode, route.toField);
  }
  newer.statements(out_.scene);
  core::X3DVersion needed = *declared;
  for (const auto &use : newer.uses) needed = std::max(needed, use.since);
  if (*declared < needed && needed.major == declared->major) out_.version = needed.str();
}

void LiveDocument::count(const X3DNode &node) {
  std::size_t bytes = 4;
  for (const auto &field : node.fields())
    if (field.isReadable() && field.access != AccessType::OutputOnly && !field.isNode()) bytes += leastBytes(node, field);
  if (bytes > room_) throw std::length_error("the scene is longer than the text may be");
  room_ -= bytes;
}

// The walk of the writers, so that every node they write gets its name.
void LiveDocument::collect(std::shared_ptr<X3DNode> node, std::size_t depth) {
  if (!node) return;
  if (depth > kMaxNestingDepth) throw std::runtime_error("the scene is nested too deep to write");
  if (const auto loaded = scope_.expandedInlines.find(node.get()); loaded != scope_.expandedInlines.end()) {
    out_.scene.expandedInlines.insert(*loaded);
    node = loaded->second;
  }
  if (!written_.insert(node.get()).second) {
    repeated_.insert(node.get());
    return;
  }
  nodes_.push_back(node);
  count(*node);
  if (const auto order = scope_.childFieldOrder.find(node.get()); order != scope_.childFieldOrder.end())
    out_.scene.childFieldOrder.insert(*order);
  if (const auto kept = scope_.opaqueChildren.find(node.get()); kept != scope_.opaqueChildren.end()) {
    out_.scene.opaqueChildren.insert(*kept);
    for (const auto &child : kept->second) collect(child, depth + 1);
  }
  if (const auto *unknown = dynamic_cast<const UnknownNode *>(node.get()))
    for (const auto &child : unknown->children) collect(child.node, depth + 1);
  if (auto *waiting = dynamic_cast<ProtoInstanceTemplate *>(node.get())) {
    collectInstance(waiting->instance, depth);
    return;
  }
  if (const auto *instance = authored_.instanceOf(*node)) {
    auto &live = out_.scene.expandedSources
                     .emplace(node.get(), liveInstance(ctx_, *instance, *node, units_ ? &source_.head.units : nullptr))
                     .first->second;
    collectInstance(live, depth);
    return;
  }
  for (const auto &field : effectiveFields(*node, ctx_.authorFields())) {
    if (!field.isNode() || !field.get || field.access == AccessType::OutputOnly) continue;
    const std::any value = field.get(*node);
    if (const auto *one = std::any_cast<SFNode>(&value)) collect(*one, depth + 1);
    else if (const auto *many = std::any_cast<MFNode>(&value))
      for (const auto &child : *many) collect(child, depth + 1);
  }
}

void LiveDocument::collectInstance(ProtoInstance &instance, std::size_t depth) {
  instances_.push_back(&instance);
  for (const auto &value : instance.fieldValues)
    for (const auto &node : value.nodeValue) collect(node, depth + 1);
}

std::string LiveDocument::freeName(const std::string &wanted) {
  std::string name = wanted;
  for (std::size_t i = 2; !names_.insert(name).second; ++i) name = wanted + "_" + std::to_string(i);
  return name;
}

void LiveDocument::rename(const std::shared_ptr<X3DNode> &node, const std::string &name) {
  nameOf_[node.get()] = name;
  if (node->getDEF() == name) return;
  oldNames_.emplace_back(node, node->getDEF());
  node->setDEF(name);
}

void LiveDocument::nameNodes() {
  if (!at_)
    for (const auto &import : scope_.imports)
      if (!import.aliasConflict) names_.insert(import.alias());
  // A name of the scene goes to the node that has it there.
  std::unordered_map<const X3DNode *, std::string> known;
  for (const auto &[name, node] : scope_.defs) {
    if (!node || !written_.contains(node.get())) continue;
    auto &chosen = known[node.get()];
    if (chosen.empty() || name == node->getDEF() || (chosen != node->getDEF() && name < chosen)) chosen = name;
  }
  for (const auto &[node, name] : known) names_.insert(name);
  for (const auto &node : nodes_) {
    if (const auto name = known.find(node.get()); name != known.end()) rename(node, name->second);
    else if (const auto own = node->getDEF(); !own.empty()) rename(node, freeName(own));
  }
  for (const auto &node : nodes_)
    if (repeated_.contains(node.get())) nameOf(node);
}

std::string LiveDocument::nameOf(const std::shared_ptr<X3DNode> &node) {
  if (!node) return {};
  if (const auto known = nameOf_.find(node.get()); known != nameOf_.end()) return known->second;
  if (!written_.contains(node.get())) return importName(node);
  rename(node, freeName(node->nodeTypeName()));
  return nameOf_.at(node.get());
}

// The IMPORT of a node that an Inline of this document exports.
std::string LiveDocument::importName(const std::shared_ptr<X3DNode> &node) {
  const auto *mount = authored_.mountOf(node.get());
  if (!mount || !written_.contains(mount)) return {};
  const auto child = source_.scene.expandedInlineScenes.find(mount);
  if (child == source_.scene.expandedInlineScenes.end() || !child->second) return {};
  for (const auto &exported : child->second->exports) {
    if (exported.aliasConflict || child->second->resolve(exported.localDEF) != node) continue;
    const auto inlined = nameOf(ctx_.sceneNodeRef(mount));
    for (const auto &import : out_.scene.imports)
      if (import.inlineDEF == inlined && import.importedDEF == exported.alias()) return import.alias();
    const auto name = freeName(exported.alias());
    out_.scene.imports.push_back({inlined, exported.alias(), name == exported.alias() ? std::string() : name});
    return name;
  }
  return {};
}

void LiveDocument::addStatements() {
  if (at_) return;
  for (const auto &import : scope_.imports) {
    const auto inlined = scope_.resolve(import.inlineDEF);
    if (import.aliasConflict || !inlined || !written_.contains(inlined.get())) continue;
    out_.scene.imports.push_back(import);
    out_.scene.imports.back().inlineDEF = nameOf(inlined);
  }
  for (const auto &exported : scope_.exports) {
    const auto node = scope_.resolve(exported.localDEF);
    const bool imported = scene_names::isImportAlias(scope_, exported.localDEF);
    if (exported.aliasConflict || (!imported && (!node || !written_.contains(node.get())))) continue;
    out_.scene.exports.push_back(exported);
    if (!imported) {
      auto &kept = out_.scene.exports.back();
      const auto name = nameOf(node);
      if (name != kept.localDEF && kept.as.empty()) kept.as = kept.localDEF;
      kept.localDEF = name;
    }
  }
}

void LiveDocument::addRoutes() {
  using Ends = std::tuple<const X3DNode *, std::string, const X3DNode *, std::string>;
  const auto live = authored_.routes();
  std::set<Ends> bound, done;
  for (const auto &route : live) bound.emplace(route.from.get(), route.fromField, route.to.get(), route.toField);
  const auto add = [&](const std::string &from, const std::string &fromField, const std::string &to,
                       const std::string &toField) {
    Route route;
    route.fromNode = from;
    route.fromField = fromField;
    route.toNode = to;
    route.toField = toField;
    out_.scene.routes.push_back(std::move(route));
  };

  // The document's own ROUTEs first, in their order and spelling. One that
  // waits for an Inline or an EXTERNPROTO is not in the event graph yet.
  if (!at_)
    for (const auto &route : scope_.routes) {
      const auto from = scope_.resolve(route.fromNode), to = scope_.resolve(route.toNode);
      const auto waits = [&](const std::string &name, const std::shared_ptr<X3DNode> &node) {
        return node ? dynamic_cast<const ProtoInstanceTemplate *>(node.get()) && written_.contains(node.get())
                    : std::ranges::any_of(out_.scene.imports, [&](const Import &import) { return import.alias() == name; });
      };
      const auto name = [&](const std::string &old, const std::shared_ptr<X3DNode> &node) {
        return node && written_.contains(node.get()) ? nameOf(node) : old;
      };
      if (waits(route.fromNode, from) || waits(route.toNode, to)) {
        const auto present = [&](const std::string &old, const std::shared_ptr<X3DNode> &node) {
          return waits(old, node) || (node && !nameOf(node).empty());
        };
        if (present(route.fromNode, from) && present(route.toNode, to))
          add(name(route.fromNode, from), route.fromField, name(route.toNode, to), route.toField);
        continue;
      }
      if (!from || !to || !ctx_.sceneNodes().contains(from.get()) || !ctx_.sceneNodes().contains(to.get())) continue;
      const auto end = [&](X3DNode &node, const std::string &field, bool asSource) -> std::optional<FieldAddress> {
        const auto endpoint = ctx_.routeEndpoint(node, field, asSource);
        if (!endpoint || endpoint->targets.empty()) return std::nullopt;
        return authored_.authoredEnd(endpoint->targets.front(), asSource);
      };
      const auto source = end(*from, route.fromField, true), sink = end(*to, route.toField, false);
      if (!source || !sink) continue;
      const Ends ends{source->node, source->field, sink->node, sink->field};
      if (!bound.contains(ends) || !done.insert(ends).second) continue;
      const auto fromName = nameOf(from), toName = nameOf(to);
      if (!fromName.empty() && !toName.empty()) add(fromName, route.fromField, toName, route.toField);
    }

  const auto declares = [&](const X3DNode &node, const std::string &field) {
    const auto *instance = authored_.instanceOf(node);
    return !instance || instance->interfaceField(field);
  };
  for (const auto &route : live) {
    const bool inside = written_.contains(route.from.get()) && written_.contains(route.to.get());
    if (!inside && (route.mount || at_)) continue; // the Inline's own, or it leaves the node
    if (done.contains({route.from.get(), route.fromField, route.to.get(), route.toField})) continue;
    const auto from = nameOf(route.from), to = nameOf(route.to);
    if (!from.empty() && !to.empty() && declares(*route.from, route.fromField) && declares(*route.to, route.toField))
      add(from, route.fromField, to, route.toField);
    else
      omitted_.push_back("the ROUTE from " + route.from->nodeTypeName() + "." + route.fromField + " to " +
                         route.to->nodeTypeName() + "." + route.toField + ": the text has no name for an end of it");
  }
}

// ROUTEs of created text to a node of an Inline that has not loaded.
void LiveDocument::addWaitingRoutes() {
  for (const auto &waiting : source_.scene.deferredProtoRoutes) {
    const auto owner = waiting.owner.lock();
    if (!owner || !written_.contains(owner.get()) || source_.scene.expandedInlineScenes.contains(owner)) continue;
    const auto end = [&](const DeferredProtoEndpoint &endpoint, bool asSource) -> std::pair<std::string, std::string> {
      if (const auto inlined = endpoint.inlineNode.lock()) {
        if (!written_.contains(inlined.get())) return {};
        const auto name = nameOf(inlined);
        for (const auto &import : out_.scene.imports)
          if (import.inlineDEF == name && import.importedDEF == endpoint.exportedName)
            return {import.alias(), endpoint.field};
        const auto alias = freeName(endpoint.exportedName);
        out_.scene.imports.push_back(
            {name, endpoint.exportedName, alias == endpoint.exportedName ? std::string() : alias});
        return {alias, endpoint.field};
      }
      if (endpoint.targets.empty()) return {};
      const auto &[weak, field] = endpoint.targets.front();
      const auto node = weak.lock();
      if (!node || !ctx_.sceneNodes().contains(node.get())) return {};
      const auto shown = authored_.authoredEnd({node.get(), field}, asSource);
      if (!shown) return {};
      return {nameOf(ctx_.sceneNodeRef(shown->node)), shown->field};
    };
    const auto from = end(waiting.source, true), to = end(waiting.sink, false);
    if (from.first.empty() || to.first.empty()) continue;
    Route route;
    route.fromNode = from.first;
    route.fromField = from.second;
    route.toNode = to.first;
    route.toField = to.second;
    out_.scene.routes.push_back(std::move(route));
  }
}

void LiveDocument::retitle(std::string &text, const std::string &now) {
  if (text == now) return;
  oldTitles_.emplace_back(&text, text);
  text = now;
}

void LiveDocument::addDeclarations() {
  if (!at_) {
    out_.scene.externProtoDeclarations = scope_.externProtoDeclarations;
    out_.scene.protoDeclarations = scope_.protoDeclarations;
    for (const auto &external : scope_.externProtoDeclarations)
      if (external) {
        declared_.emplace(external.get(), external->name);
        protoNames_.insert(external->name);
      }
    for (const auto &local : scope_.protoDeclarations)
      if (local) {
        declared_.emplace(local.get(), local->name);
        protoNames_.insert(local->name);
      }
  }
  for (auto *instance : instances_)
    if (instance->declaration || instance->externDeclaration)
      retitle(instance->name, declare(instance->declaration, instance->externDeclaration));
}

// The name the declaration has in the document. One that only created text
// knows joins it, after those it uses itself.
std::string LiveDocument::declare(const std::shared_ptr<ProtoDeclaration> &local,
                                  const std::shared_ptr<ExternProtoDeclaration> &external) {
  const void *key = external ? static_cast<const void *>(external.get()) : local.get();
  if (const auto known = declared_.find(key); known != declared_.end()) return known->second;
  std::string &title = external ? external->name : local->name;
  const std::string wanted = title;
  declared_.emplace(key, wanted);
  if (!external) {
    const auto use = [&](ProtoInstance &nested) {
      retitle(nested.name, declare(nested.declaration, nested.externDeclaration));
    };
    DeclaredInstances<decltype(use)>(use).visit(*local);
  }
  const auto textOf = [](const std::shared_ptr<ProtoDeclaration> &one, const std::shared_ptr<ExternProtoDeclaration> &other) {
    Scene only;
    if (other) only.externProtoDeclarations = {other};
    else only.protoDeclarations = {one};
    return codec::XmlWriter{}.writeScene(only);
  };
  if (!protoNames_.insert(wanted).second) {
    auto &others = declaredText_[wanted];
    if (others.empty()) {
      for (const auto &other : out_.scene.externProtoDeclarations)
        if (other && other->name == wanted) others.emplace_back(textOf(nullptr, other), wanted);
      for (const auto &other : out_.scene.protoDeclarations)
        if (other && other->name == wanted) others.emplace_back(textOf(other, nullptr), wanted);
    }
    auto text = textOf(local, external);
    for (const auto &[other, name] : others)
      if (other == text) return declared_[key] = name;
    std::string name;
    for (std::size_t i = 2; name.empty() || !protoNames_.insert(name).second; ++i)
      name = wanted + "_" + std::to_string(i);
    others.emplace_back(std::move(text), name);
    retitle(title, name);
    declared_[key] = name;
  }
  if (external) out_.scene.externProtoDeclarations.push_back(external);
  else out_.scene.protoDeclarations.push_back(local);
  return declared_[key];
}

} // namespace x3d::runtime
