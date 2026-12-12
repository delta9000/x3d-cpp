#include "c_api_internal.hpp"

#include "FieldRead.hpp"
#include "FieldTypeMatch.hpp"
#include "X3DProtoExpand.hpp"

#include <any>
#include <cstdlib>
#include <cstring>

using namespace x3d::c_api;
using x3d::core::AccessType;
using x3d::core::FieldInfo;

namespace {

sdk::SceneBuilder &editorOf(x3d_doc &doc) {
  if (!doc.editor) doc.editor = std::make_unique<sdk::SceneBuilder>(std::move(doc.document));
  return *doc.editor;
}

// Run a builder call, reporting its checks as argument errors.
template <class F> auto edit(F &&fn) {
  try {
    return fn();
  } catch (const std::invalid_argument &e) {
    throw OwnedError{X3D_ERR_ARGUMENT, e.what()};
  }
}

x3d_doc_node *handleFor(x3d_doc &doc, const std::shared_ptr<sdk::X3DNode> &node) {
  auto &slot = doc.handles[node.get()];
  if (!slot) slot = std::make_unique<x3d_doc_node>(x3d_doc_node{&doc, node});
  return slot.get();
}

x3d_doc_node &checkedDocNode(x3d_doc &doc, const x3d_doc_node *pointer) {
  auto &handle = required(const_cast<x3d_doc_node *>(pointer));
  require(handle.doc == &doc, X3D_ERR_ARGUMENT, "node belongs to another document");
  return handle;
}

std::string_view keep(x3d_doc &doc, std::size_t slot, std::string text) {
  doc.scratch[slot] = std::move(text);
  return doc.scratch[slot];
}

runtime::ProtoInstance *instanceOf(x3d_doc &doc, const sdk::X3DNode &node) {
  auto &sources = doc.doc().scene.expandedSources;
  const auto it = sources.find(const_cast<sdk::X3DNode *>(&node));
  return it == sources.end() ? nullptr : &it->second;
}

const std::vector<runtime::ProtoField> &interfaceOf(const runtime::ProtoInstance &instance) {
  if (instance.declaration) return instance.declaration->interface;
  require(instance.externDeclaration != nullptr, X3D_ERR_INTERNAL, "PROTO instance without a declaration");
  return instance.externDeclaration->interface;
}

const runtime::ProtoField &interfaceField(const runtime::ProtoInstance &instance, const char *name) {
  require(name && *name, X3D_ERR_ARGUMENT, "field name is empty");
  for (const auto &f : interfaceOf(instance))
    if (f.name == name) return f;
  throw OwnedError{X3D_ERR_NOT_FOUND, "PROTO " + instance.name + " has no field '" + name + "'"};
}

// The node's fields: reflected, then author-declared.
std::vector<FieldInfo> docFields(x3d_doc &doc, const sdk::X3DNode &node) {
  std::vector<FieldInfo> fields(node.fields().begin(), node.fields().end());
  if (const auto &store = doc.doc().scene.authorFields)
    for (auto &f : store->authorFields(node)) fields.push_back(std::move(f));
  return fields;
}

struct DocField {
  FieldInfo info;
  bool author = false;
};

DocField docField(x3d_doc &doc, const sdk::X3DNode &node, const char *name) {
  require(name && *name, X3D_ERR_ARGUMENT, "field name is empty");
  if (const auto *f = runtime::findField(node, name)) return {*f, false};
  if (const auto &store = doc.doc().scene.authorFields)
    for (auto &f : store->authorFields(node))
      if (f.x3dName == name) return {std::move(f), true};
  throw OwnedError{X3D_ERR_NOT_FOUND, std::string(node.nodeTypeName()) + " has no field '" + name + "'"};
}

std::any parseText(x3d::core::X3DFieldType type, const std::string &field, const char *text) {
  require(text != nullptr, X3D_ERR_ARGUMENT, "text is null");
  if (auto problem = x3d::codec::checkValueSyntax(type, text))
    throw OwnedError{X3D_ERR_PARSE, field + ": " + *problem};
  std::any value = x3d::codec::parseValue(type, text);
  require(value.has_value(), X3D_ERR_PARSE, "the value cannot be parsed from text");
  return value;
}

bool holdsNodes(x3d::core::X3DFieldType type) {
  return type == x3d::core::X3DFieldType::SFNode || type == x3d::core::X3DFieldType::MFNode;
}

// The nodes in a slot: the root list, a reflected node field or an author one.
std::vector<std::shared_ptr<sdk::X3DNode>> slotNodes(x3d_doc &doc, const x3d_doc_node *parent,
                                                     const char *field) {
  if (!parent) return doc.doc().scene.rootNodes;
  const auto &node = *checkedDocNode(doc, parent).node;
  require(!instanceOf(doc, node), X3D_ERR_UNSUPPORTED,
          "the node fields of a PROTO instance are not editable");
  const auto f = docField(doc, node, field);
  require(holdsNodes(f.info.type), X3D_ERR_TYPE, "the field does not hold nodes");
  const std::any value = f.author ? doc.doc().scene.authorFields->getValue(node, f.info.x3dName)
                                  : (f.info.get ? f.info.get(node) : std::any{});
  if (!value.has_value()) return {};
  if (f.info.type == x3d::core::X3DFieldType::SFNode) {
    auto one = std::any_cast<x3d::core::SFNode>(value);
    return one ? std::vector<std::shared_ptr<sdk::X3DNode>>{one} : std::vector<std::shared_ptr<sdk::X3DNode>>{};
  }
  return std::any_cast<x3d::core::MFNode>(value);
}

bool reachable(x3d_doc &doc, const sdk::X3DNode *node) {
  bool found = false;
  std::unordered_set<const sdk::X3DNode *> seen;
  auto visit = [&](const std::shared_ptr<sdk::X3DNode> &n) { found = found || n.get() == node; };
  for (const auto &root : doc.doc().scene.rootNodes)
    if (root && !found) x3d::authoring::detail::walkNodes(root, seen, visit);
  return found;
}

// Drop what a PROTO instance's body keeps outside the node graph: its peer
// nodes (§4.4.4.3) and its internal ROUTEs.
void retireBody(x3d_doc &doc, const std::shared_ptr<sdk::X3DNode> &primary) {
  auto &scene = doc.doc().scene;
  std::unordered_set<const sdk::X3DNode *> body, seen, peers;
  auto collect = [&](const std::shared_ptr<sdk::X3DNode> &n) { body.insert(n.get()); };
  x3d::authoring::detail::walkNodes(primary, seen, collect);
  for (const auto &placement : scene.protoPeerPlacements)
    if (placement.primary.lock() == primary)
      if (auto peer = placement.peer.lock()) {
        peers.insert(peer.get());
        x3d::authoring::detail::walkNodes(peer, seen, collect);
      }
  std::erase_if(scene.protoPeerPlacements, [&](const auto &p) { return p.primary.lock() == primary; });
  std::erase_if(scene.protoPeerNodes, [&](const auto &n) { return peers.count(n.get()) > 0; });
  std::erase_if(scene.resolvedProtoRoutes, [&](const runtime::ResolvedProtoRoute &r) {
    return body.count(r.from.get()) || body.count(r.to.get());
  });
}

// Rebuild a PROTO instance's body after an interface value changed, and put
// the new body where the old one was.
void reexpand(x3d_doc &doc, x3d_doc_node &handle, runtime::ProtoInstance instance) {
  auto &scene = doc.doc().scene;
  const auto old = handle.node;
  runtime::ExpandGuard guard;
  std::vector<runtime::ProtoWarning> warnings;
  const auto resolver = doc.pendingProtoResolver ? doc.pendingProtoResolver : x3d::codec::localFileProtoResolver;
  auto fresh = runtime::expandInstance(instance, scene, resolver, doc.baseDir, guard, warnings);
  if (!fresh)
    throw OwnedError{X3D_ERR_UNSUPPORTED, "PROTO " + instance.name + " could not be expanded" +
                                              (warnings.empty() ? "" : ": " + warnings.front().detail)};
  fresh->setDEF(old->getDEF());
  if (!doc.retired.erase(old.get())) retireBody(doc, old);
  // Every slot that held the old body now holds the new one.
  for (auto &root : scene.rootNodes)
    if (root == old) root = fresh;
  std::unordered_set<const sdk::X3DNode *> seen;
  auto swap = [&](const std::shared_ptr<sdk::X3DNode> &n) {
    for (const auto &f : n->fields()) {
      if (!holdsNodes(f.type) || !f.get || !f.set) continue;
      const std::any v = f.get(*n);
      if (f.type == x3d::core::X3DFieldType::SFNode) {
        if (std::any_cast<const x3d::core::SFNode &>(v) == old) f.set(*n, std::any(x3d::core::SFNode(fresh)));
      } else {
        auto list = std::any_cast<x3d::core::MFNode>(v);
        bool hit = false;
        for (auto &c : list)
          if (c == old) c = fresh, hit = true;
        if (hit) f.set(*n, std::any(std::move(list)));
      }
    }
  };
  for (const auto &root : scene.rootNodes)
    if (root && root != fresh) x3d::authoring::detail::walkNodes(root, seen, swap);
  if (const std::string def = old->getDEF(); !def.empty()) {
    auto it = scene.defs.find(def);
    if (it != scene.defs.end() && it->second == old) it->second = fresh;
  }
  for (auto &r : scene.routes) {
    if (r.from.lock() == old) r.from = fresh;
    if (r.to.lock() == old) r.to = fresh;
  }
  instance.expanded = true;
  scene.expandedSources.erase(old.get());
  scene.expandedSources[fresh.get()] = std::move(instance);
  if (!reachable(doc, fresh.get())) {
    retireBody(doc, fresh);
    doc.retired.insert(fresh.get());
  }
  auto owned = std::move(doc.handles[old.get()]);
  doc.handles.erase(old.get());
  handle.node = fresh;
  doc.handles[fresh.get()] = std::move(owned);
}

} // namespace

extern "C" {

x3d_status x3d_doc_create_node(x3d_doc *pointer, const char *type, x3d_doc_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    require(type && *type, X3D_ERR_ARGUMENT, "node type is empty");
    auto &builder = editorOf(doc);
    auto &scene = doc.doc().scene;
    std::shared_ptr<sdk::X3DNode> node;
    const auto proto = scene.findProto(type);
    std::shared_ptr<runtime::ExternProtoDeclaration> externProto;
    for (const auto &e : scene.externProtoDeclarations)
      if (e && e->name == type) externProto = e;
    if (proto || externProto) {
      runtime::ProtoInstance instance;
      instance.name = type;
      instance.declaration = proto;
      if (!proto) instance.externDeclaration = externProto;
      runtime::ExpandGuard guard;
      std::vector<runtime::ProtoWarning> warnings;
      const auto resolver = doc.pendingProtoResolver ? doc.pendingProtoResolver : x3d::codec::localFileProtoResolver;
      node = runtime::expandInstance(instance, scene, resolver, doc.baseDir, guard, warnings);
      if (!node)
        throw OwnedError{X3D_ERR_UNSUPPORTED, std::string("PROTO ") + type + " could not be expanded" +
                                                  (warnings.empty() ? "" : ": " + warnings.front().detail)};
      instance.expanded = true;
      scene.expandedSources[node.get()] = std::move(instance);
      retireBody(doc, node); // live once inserted
      doc.retired.insert(node.get());
    } else {
      node = edit([&] { return builder.create(type).shared(); });
    }
    result = handleFor(doc, node);
  });
}

x3d_status x3d_doc_find_def(x3d_doc *pointer, const char *def_name, x3d_doc_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    require(def_name && *def_name, X3D_ERR_ARGUMENT, "DEF name is empty");
    auto node = doc.doc().scene.resolve(def_name);
    require(bool(node), X3D_ERR_NOT_FOUND, "unknown DEF name");
    result = handleFor(doc, node);
  });
}

x3d_status x3d_doc_node_describe(x3d_doc *pointer, const x3d_doc_node *handle, x3d_doc_node_info *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &node = *checkedDocNode(doc, handle).node;
    const auto *instance = instanceOf(doc, node);
    result.type = viewOf(keep(doc, 0, instance ? instance->name : std::string(node.nodeTypeName())));
    result.def = viewOf(keep(doc, 1, node.getDEF()));
    result.proto_instance = instance != nullptr;
    result.in_scene = reachable(doc, &node);
  });
}

x3d_status x3d_doc_set_def(x3d_doc *pointer, x3d_doc_node *handle, const char *def_name) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &node = checkedDocNode(doc, handle);
    auto &builder = editorOf(doc);
    if (!def_name || !*def_name) edit([&] { builder.undefine(node.node); });
    else edit([&] { builder.define(node.node, def_name); });
  });
}

x3d_status x3d_doc_field_count(x3d_doc *pointer, const x3d_doc_node *handle, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &node = *checkedDocNode(doc, handle).node;
    if (const auto *instance = instanceOf(doc, node)) result = interfaceOf(*instance).size();
    else result = docFields(doc, node).size();
  });
}

x3d_status x3d_doc_field_desc(x3d_doc *pointer, const x3d_doc_node *handle, size_t index,
                              x3d_field_desc *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &node = *checkedDocNode(doc, handle).node;
    if (const auto *instance = instanceOf(doc, node)) {
      const auto &fields = interfaceOf(*instance);
      require(index < fields.size(), X3D_ERR_NOT_FOUND, "field index is out of range");
      keep(doc, 2, fields[index].name);
      result = {doc.scratch[2].c_str(), x3d::c_api::typeTag(fields[index].type), accessOf(fields[index].access)};
      return;
    }
    const auto fields = docFields(doc, node);
    require(index < fields.size(), X3D_ERR_NOT_FOUND, "field index is out of range");
    keep(doc, 2, fields[index].x3dName);
    result = {doc.scratch[2].c_str(), x3d::c_api::typeTag(fields[index]), accessOf(fields[index].access)};
  });
}

x3d_status x3d_doc_get_field_text(x3d_doc *pointer, const x3d_doc_node *handle, const char *field,
                                  x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &node = *checkedDocNode(doc, handle).node;
    std::string text;
    if (const auto *instance = instanceOf(doc, node)) {
      const auto &f = interfaceField(*instance, field);
      require(!holdsNodes(f.type), X3D_ERR_TYPE, "the field holds nodes");
      const auto *given = runtime::proto_detail::instanceValue(*instance, f.name);
      const std::any &value = given && given->value.has_value() ? given->value : f.value;
      require(value.has_value(), X3D_ERR_NOT_READABLE, "the field holds no value");
      text = x3d::codec::formatValue(f.type, value);
    } else {
      const auto f = docField(doc, node, field);
      require(!holdsNodes(f.info.type), X3D_ERR_TYPE, "the field holds nodes; use x3d_doc_child");
      if (f.info.isEnum() && f.info.getEnumString) {
        text = f.info.getEnumString(node);
      } else {
        const std::any value = f.author ? doc.doc().scene.authorFields->getValue(node, f.info.x3dName)
                                        : (f.info.get ? f.info.get(node) : std::any{});
        require(value.has_value(), X3D_ERR_NOT_READABLE, "the field holds no value");
        text = x3d::codec::formatValue(f.info.type, value);
      }
    }
    auto *data = static_cast<char *>(std::malloc(text.size() + 1));
    if (!data) throw std::bad_alloc();
    std::memcpy(data, text.c_str(), text.size() + 1);
    result = {data, text.size()};
  });
}

x3d_status x3d_doc_set_field_text(x3d_doc *pointer, x3d_doc_node *handle, const char *field,
                                  const char *text) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &node = checkedDocNode(doc, handle);
    auto &builder = editorOf(doc);
    require(text != nullptr, X3D_ERR_ARGUMENT, "text is null");
    if (auto *instance = instanceOf(doc, *node.node)) {
      const auto &f = interfaceField(*instance, field);
      require(!holdsNodes(f.type), X3D_ERR_TYPE, "the field holds nodes");
      require(f.access == AccessType::InputOutput || f.access == AccessType::InitializeOnly,
              X3D_ERR_NOT_WRITABLE, "the field holds no value");
      auto copy = *instance;
      runtime::ProtoFieldValue value;
      value.name = f.name;
      value.value = parseText(f.type, f.name, text);
      runtime::proto_detail::setInstanceFieldValue(copy, std::move(value));
      reexpand(doc, node, std::move(copy));
      return;
    }
    const auto f = docField(doc, *node.node, field);
    require(!holdsNodes(f.info.type), X3D_ERR_TYPE, "the field holds nodes; use x3d_doc_insert");
    require(f.info.access == AccessType::InputOutput || f.info.access == AccessType::InitializeOnly,
            X3D_ERR_NOT_WRITABLE, "the field holds no value");
    if (f.author) {
      doc.doc().scene.authorFields->setValue(*node.node, f.info.x3dName,
                                             parseText(f.info.type, f.info.x3dName, text));
      return;
    }
    if (!f.info.isEnum()) parseText(f.info.type, f.info.x3dName, text); // report bad text as PARSE
    try {
      x3d::authoring::Node<sdk::X3DNode>(builder, node.node).set(f.info.x3dName, std::string(text));
    } catch (const std::invalid_argument &e) {
      throw OwnedError{f.info.isEnum() ? X3D_ERR_PARSE : X3D_ERR_ARGUMENT, e.what()};
    }
  });
}

x3d_status x3d_doc_child_count(x3d_doc *pointer, const x3d_doc_node *parent, const char *field,
                               size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    result = slotNodes(doc, parent, field).size();
  });
}

x3d_status x3d_doc_child(x3d_doc *pointer, const x3d_doc_node *parent, const char *field, size_t index,
                         x3d_doc_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto nodes = slotNodes(doc, parent, field);
    require(index < nodes.size() && nodes[index], X3D_ERR_NOT_FOUND, "no node at this index");
    result = handleFor(doc, nodes[index]);
  });
}

x3d_status x3d_doc_insert(x3d_doc *pointer, x3d_doc_node *parent, const char *field, size_t index,
                          x3d_doc_node *child) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &node = checkedDocNode(doc, child);
    auto &builder = editorOf(doc);
    std::shared_ptr<sdk::X3DNode> into;
    if (parent) {
      into = checkedDocNode(doc, parent).node;
      require(!instanceOf(doc, *into), X3D_ERR_UNSUPPORTED,
              "the node fields of a PROTO instance are not editable");
      if (field && *field && !runtime::findField(*into, field)) {
        const auto f = docField(doc, *into, field); // an author field, or NOT_FOUND
        require(holdsNodes(f.info.type), X3D_ERR_TYPE, "the field does not hold nodes");
        throw OwnedError{X3D_ERR_UNSUPPORTED, "inserting into an author-declared field is not supported"};
      }
    }
    if (const auto *instance = instanceOf(doc, *node.node); instance && instance->containerField != "children" &&
                                                            (!field || !*field) && into)
      field = instance->containerField.c_str();
    edit([&] { builder.insert(into, field ? field : "", index, node.node); });
    // A PROTO instance coming back into the scene gets a fresh body.
    std::vector<std::shared_ptr<sdk::X3DNode>> revive;
    std::unordered_set<const sdk::X3DNode *> seen;
    auto find = [&](const std::shared_ptr<sdk::X3DNode> &n) {
      if (doc.retired.count(n.get())) revive.push_back(n);
    };
    x3d::authoring::detail::walkNodes(node.node, seen, find);
    for (const auto &n : revive) {
      doc.retired.erase(n.get());
      reexpand(doc, *handleFor(doc, n), *instanceOf(doc, *n));
    }
  });
}

x3d_status x3d_doc_remove(x3d_doc *pointer, x3d_doc_node *parent, const char *field, size_t index) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &builder = editorOf(doc);
    std::shared_ptr<sdk::X3DNode> from;
    if (parent) {
      from = checkedDocNode(doc, parent).node;
      require(!instanceOf(doc, *from), X3D_ERR_UNSUPPORTED,
              "the node fields of a PROTO instance are not editable");
      require(field && *field, X3D_ERR_ARGUMENT, "field name is empty");
      if (!runtime::findField(*from, field)) {
        docField(doc, *from, field); // NOT_FOUND for an unknown field
        throw OwnedError{X3D_ERR_UNSUPPORTED, "removing from an author-declared field is not supported"};
      }
    }
    const auto taken = edit([&] { return builder.remove(from, field ? field : "", index); });
    // PROTO instances that left the scene stop running their bodies.
    std::unordered_set<const sdk::X3DNode *> seen, live;
    auto mark = [&](const std::shared_ptr<sdk::X3DNode> &n) { live.insert(n.get()); };
    for (const auto &root : doc.doc().scene.rootNodes)
      if (root) x3d::authoring::detail::walkNodes(root, live, mark);
    std::vector<std::shared_ptr<sdk::X3DNode>> gone;
    auto find = [&](const std::shared_ptr<sdk::X3DNode> &n) {
      if (instanceOf(doc, *n) && !doc.retired.count(n.get()) && !live.count(n.get())) gone.push_back(n);
    };
    if (taken) x3d::authoring::detail::walkNodes(taken, seen, find);
    for (const auto &n : gone) {
      retireBody(doc, n);
      doc.retired.insert(n.get());
    }
  });
}

x3d_status x3d_doc_route_count(x3d_doc *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(pointer).doc().scene.routes.size();
  });
}

x3d_status x3d_doc_route(x3d_doc *pointer, size_t index, x3d_route_info *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &doc = required(pointer);
    const auto &routes = doc.doc().scene.routes;
    require(index < routes.size(), X3D_ERR_NOT_FOUND, "route index is out of range");
    const auto &r = routes[index];
    result.from_node = viewOf(keep(doc, 0, r.fromNode));
    result.from_field = viewOf(keep(doc, 1, r.fromField));
    result.to_node = viewOf(keep(doc, 2, r.toNode));
    result.to_field = viewOf(keep(doc, 3, r.toField));
  });
}

x3d_status x3d_doc_add_route(x3d_doc *pointer, x3d_doc_node *from, const char *from_field, x3d_doc_node *to,
                             const char *to_field) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &source = checkedDocNode(doc, from);
    auto &sink = checkedDocNode(doc, to);
    require(from_field && *from_field && to_field && *to_field, X3D_ERR_ARGUMENT, "field name is empty");
    auto &builder = editorOf(doc);
    // The builder's route() sees reflected fields only, so every endpoint is
    // checked here, then added unchecked.
    struct End {
      x3d::core::X3DFieldType type;
      AccessType access;
    };
    const auto describeEnd = [&](const sdk::X3DNode &node, const std::string &name) -> End {
      if (const auto *instance = instanceOf(doc, node)) {
        std::string bare = name;
        for (const auto &f : interfaceOf(*instance))
          if (f.name == name) return End{f.type, f.access};
        if (bare.rfind("set_", 0) == 0) bare = bare.substr(4);
        else if (bare.size() > 8 && bare.compare(bare.size() - 8, 8, "_changed") == 0)
          bare = bare.substr(0, bare.size() - 8);
        for (const auto &f : interfaceOf(*instance))
          if (f.name == bare && f.access == AccessType::InputOutput) return End{f.type, f.access};
        throw OwnedError{X3D_ERR_NOT_FOUND, "PROTO " + instance->name + " has no field '" + name + "'"};
      }
      if (const auto *f = x3d::authoring::detail::findRouteField(node, name)) return End{f->type, f->access};
      const auto f = docField(doc, node, name.c_str());
      return End{f.info.type, f.info.access};
    };
    const End s = describeEnd(*source.node, from_field), d = describeEnd(*sink.node, to_field);
    require(s.access == AccessType::OutputOnly || s.access == AccessType::InputOutput, X3D_ERR_ARGUMENT,
            "the source field is not an output");
    require(d.access == AccessType::InputOnly || d.access == AccessType::InputOutput, X3D_ERR_ARGUMENT,
            "the destination field is not an input");
    require(runtime::sameWireType(s.type, d.type), X3D_ERR_TYPE, "the fields have different types");
    edit([&] { builder.routeUnchecked(source.node, from_field, sink.node, to_field); });
  });
}

x3d_status x3d_doc_remove_route(x3d_doc *pointer, size_t index) {
  return boundary([&] {
    auto &doc = required(pointer);
    auto &builder = editorOf(doc);
    require(index < doc.doc().scene.routes.size(), X3D_ERR_NOT_FOUND, "route index is out of range");
    edit([&] { builder.unroute(index); });
  });
}

} // extern "C"
