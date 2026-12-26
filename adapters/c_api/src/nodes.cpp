#include "c_api_internal.hpp"

#include "FieldRead.hpp"
#include "SceneInfo.hpp"

using namespace x3d::c_api;
using x3d::core::AccessType;
using x3d::core::FieldInfo;

namespace x3d::c_api {

// Live while the node is in the scene and its DEF still names it.
std::shared_ptr<sdk::X3DNode> resolve(const x3d_session &session, const x3d_node &handle) {
  // An anonymous handle (no DEF name) follows its node until it is detached.
  if (handle.unplaced) return {};
  const auto &context = session.runtime->context();
  auto node = handle.def.empty() ? context.lockById(handle.id) : session.runtime->scene().resolve(handle.def);
  if (node && !context.isStaticDescendant(node.get()) && session.runtime->nodeById(handle.id) == node.get())
    return node;
  return {};
}

std::shared_ptr<sdk::X3DNode> checkedNode(const x3d_session &session, const x3d_node *pointer) {
  const auto &handle = required(pointer);
  require(handle.session == &session, X3D_ERR_ARGUMENT, "node belongs to another session");
  auto node = resolve(session, handle);
  require(bool(node), X3D_ERR_DETACHED, "DEF binding has been detached");
  return node;
}

const x3d_node *handleFor(const x3d_session &session, sdk::NodeId id, const sdk::X3DNode *node) {
  const std::string &def = node->getDEF();
  if (!def.empty() && session.runtime->scene().resolve(def).get() == node) {
    auto &handles = session.nodes[def];
    if (handles.empty() || handles.back()->id != id)
      handles.push_back(std::make_unique<x3d_node>(x3d_node{&session, def, id, {}}));
    return handles.back().get();
  }
  // A node that has left the scene keeps the handle it was known by.
  if (session.runtime->nodeById(id) != node)
    if (const auto named = session.nodes.find(def); named != session.nodes.end())
      for (const auto &known : named->second)
        if (known->id == id) return known.get();
  auto &slot = session.anonymous[id];
  if (!slot) slot = std::make_unique<x3d_node>(x3d_node{&session, std::string{}, id, {}});
  return slot.get();
}

const x3d_node *handleFor(const x3d_session &session, const std::shared_ptr<sdk::X3DNode> &node) {
  return handleFor(session, session.runtime->idOf(node), node.get());
}

// A node the runtime reports by address (one it found in the scene). The
// identity holds the node's owner, so an anonymous handle can lock it.
const x3d_node *handleFor(const x3d_session &session, const sdk::X3DNode *node) {
  if (auto owner = session.runtime->context().sceneNodeRef(node)) return handleFor(session, owner);
  return handleFor(session, session.runtime->idOf(node), node);
}

x3d_access accessOf(AccessType access) {
  switch (access) {
  case AccessType::InitializeOnly: return X3D_ACCESS_INITIALIZE_ONLY;
  case AccessType::InputOnly: return X3D_ACCESS_INPUT_ONLY;
  case AccessType::OutputOnly: return X3D_ACCESS_OUTPUT_ONLY;
  case AccessType::InputOutput: return X3D_ACCESS_INPUT_OUTPUT;
  }
  return X3D_ACCESS_INPUT_OUTPUT;
}

} // namespace x3d::c_api

namespace {

const char *accessName(AccessType access) {
  switch (access) {
  case AccessType::InitializeOnly: return "initializeOnly";
  case AccessType::InputOnly: return "inputOnly";
  case AccessType::OutputOnly: return "outputOnly";
  case AccessType::InputOutput: return "inputOutput";
  }
  return "inputOutput";
}

FieldInfo findField(const x3d_session &session, const sdk::X3DNode &node, const char *name,
                    bool listener = false) {
  require(name && *name, X3D_ERR_ARGUMENT, "field name is empty");
  auto &context = session.runtime->context();
  if (auto iface = context.protoFieldInfo(node, name)) return std::move(*iface);
  if (auto field = runtime::findEffectiveField(node, context.authorFields(), name)) return std::move(*field);
  // An outputOnly field or a Script can have a literal name ending in
  // _changed. Only try the ROUTE source alias after exact lookup failed.
  constexpr std::string_view suffix = "_changed";
  std::string_view source(name);
  if (listener && source.size() > suffix.size() && source.ends_with(suffix)) {
    source.remove_suffix(suffix.size());
    if (auto field = runtime::findEffectiveField(node, context.authorFields(), source);
        field && field->access == AccessType::InputOutput)
      return std::move(*field);
  }
  throw OwnedError{X3D_ERR_NOT_FOUND, node.nodeTypeName() + " has no field '" + name + "'"};
}

x3d_field_desc describe(const x3d_session &session, const FieldInfo &field) {
  return {session.text.name(field.x3dName).c_str(), x3d::c_api::typeTag(field), accessOf(field.access)};
}

x3d_status queueInput(x3d_session *pointer, const x3d_node *handle, const char *name,
                      const x3d_value *value, bool event) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    auto field = findField(session, *node, name);
    const bool writable = field.isWritable() && (field.access == AccessType::InputOutput ||
                                                 (event && field.access == AccessType::InputOnly));
    if (!writable)
      throw OwnedError{X3D_ERR_NOT_WRITABLE,
                       node->nodeTypeName() + "." + field.x3dName + " is " + accessName(field.access) +
                           (field.access == AccessType::InputOnly ? ": post an event to it" : ", which a host cannot write")};
    auto input = x3d::c_api::copyInput(field, required(value));
    session.pending.push_back({handle, std::move(field.x3dName), std::move(input)});
  });
}

} // namespace

extern "C" {

x3d_status x3d_session_find_def(const x3d_session *pointer, const char *def_name, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    require(def_name && *def_name, X3D_ERR_ARGUMENT, "DEF name is empty");
    auto node = session.runtime->scene().resolve(def_name);
    if (!node || session.runtime->context().isStaticDescendant(node.get()))
      throw OwnedError{X3D_ERR_NOT_FOUND, "no node has the DEF name '" + std::string(def_name) + "'"};
    const auto id = session.runtime->idOf(node);
    auto &handles = session.nodes[def_name];
    if (handles.empty() || handles.back()->id != id)
      handles.push_back(std::make_unique<x3d_node>(x3d_node{&session, def_name, id, {}}));
    result = handles.back().get();
  });
}

x3d_status x3d_session_node_path(const x3d_session *pointer, const x3d_node *handle, x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    const auto path = session.runtime->pathOf(node.get());
    require(path.has_value(), X3D_ERR_NOT_FOUND, "no root reaches the node");
    result = ownedBuffer(runtime::formatNodePath(*path));
  });
}

x3d_status x3d_session_find_path(const x3d_session *pointer, const char *text, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    require(text, X3D_ERR_ARGUMENT, "path is null");
    std::string error;
    const auto path = runtime::parseNodePath(text, error);
    if (!path) throw OwnedError{X3D_ERR_ARGUMENT, "malformed path: " + error};
    auto *node = session.runtime->findByPath(*path);
    require(node && !session.runtime->context().isStaticDescendant(node), X3D_ERR_NOT_FOUND,
            "no node at the path");
    result = handleFor(session, node);
  });
}

x3d_status x3d_session_get_field(const x3d_session *pointer, const x3d_node *handle,
                                 const char *field, x3d_field_value **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    result = new x3d_field_value(x3d::c_api::readValue(findField(session, *node, field), *node));
  });
}

x3d_status x3d_field_value_view(const x3d_field_value *value, x3d_value *out) {
  return boundary([&] {
    auto &result = output(out);
    result = required(value).view();
  });
}

void x3d_field_value_free(x3d_field_value *value) { delete value; }

x3d_status x3d_session_set_field(x3d_session *session, const x3d_node *node,
                                 const char *field, const x3d_value *value) {
  return queueInput(session, node, field, value, false);
}

x3d_status x3d_session_post_event(x3d_session *session, const x3d_node *node,
                                  const char *field, const x3d_value *value) {
  return queueInput(session, node, field, value, true);
}

x3d_status x3d_session_add_field_listener(x3d_session *pointer, const x3d_node *handle,
                                          const char *field, x3d_field_listener callback,
                                          void *user, x3d_listener_id *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    require(callback, X3D_ERR_ARGUMENT, "listener callback is null");
    const auto node = checkedNode(session, handle);
    auto info = findField(session, *node, field, true);
    if (info.access != AccessType::InputOutput && info.access != AccessType::OutputOnly)
      throw OwnedError{X3D_ERR_NOT_READABLE, node->nodeTypeName() + "." + info.x3dName + " is " +
                                                 accessName(info.access) + ", which sends no events to hear"};
    x3d::c_api::checkReadable(info);
    // Follow the generation-checked handle so a pending EXTERNPROTO can
    // acquire a body without losing its listener. Report the observed name
    // even when the runtime delivers the event through an IS body field.
    result = session.runtime->context().observe(
        node.get(), info.x3dName,
        [state = &session, handle, callback, user,
         name = info.x3dName](const sdk::X3DExecutionContext::FieldEvent &e) {
          if (!state->busy || !resolve(*state, *handle)) return;
          const auto value = e.fieldValue();
          if (!value) return;
          const auto payload = x3d::c_api::wireValue(*value);
          const auto view = payload.view();
          callback(user, handle, name.c_str(), &view);
        });
    session.listeners.insert(result);
  });
}

x3d_status x3d_session_remove_field_listener(x3d_session *pointer, x3d_listener_id id) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    require(session.listeners.erase(id) != 0, X3D_ERR_NOT_FOUND, "unknown listener ID");
    session.runtime->context().removeListener(id); // already gone if its node was detached
  });
}

x3d_status x3d_session_node_type(const x3d_session *pointer, const x3d_node *handle, x3d_string *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    result = viewOf(session.text.name(node->nodeTypeName()));
  });
}

x3d_status x3d_session_field_count(const x3d_session *pointer, const x3d_node *handle, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    result = runtime::scene_info::fields(session.runtime->context(), &session.runtime->scene(), *node).size();
  });
}

x3d_status x3d_session_field_at(const x3d_session *pointer, const x3d_node *handle, size_t index,
                                  x3d_field_desc *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    const auto fields = runtime::scene_info::fields(session.runtime->context(), &session.runtime->scene(), *node);
    require(index < fields.size(), X3D_ERR_NOT_FOUND, "field index is out of range");
    result = describe(session, fields[index]);
  });
}

x3d_status x3d_session_find_field(const x3d_session *pointer, const x3d_node *handle, const char *field,
                                  x3d_field_desc *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    result = describe(session, findField(session, *node, field));
  });
}

} // extern "C"
