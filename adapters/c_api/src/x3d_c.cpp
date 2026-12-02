#include "field_value.hpp"

#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;
namespace runtime = x3d::runtime;
using x3d::c_api::Error;
using x3d::c_api::require;
using x3d::core::AccessType;
using x3d::core::FieldInfo;

struct x3d_doc {
  sdk::X3DDocument document;
  std::string baseDir;
};

struct x3d_diagnostics {
  struct Entry {
    x3d_diagnostic_category category;
    x3d_diagnostic_severity severity;
    std::string message;
  };
  std::vector<Entry> entries;
};

struct x3d_node {
  const x3d_session *session;
  std::string def;
  std::weak_ptr<sdk::X3DNode> node;
};

struct x3d_session {
  struct PendingEvent {
    const x3d_node *node;
    std::string field;
    std::any value;
  };
  struct Listener {
    const x3d_node *node;
    std::string field;
    x3d_field_listener callback;
    void *user;
  };

  const std::thread::id thread = std::this_thread::get_id();
  bool busy = false;
  bool failed = false;
  std::optional<double> lastTick;
  std::unordered_map<std::string, std::vector<std::unique_ptr<x3d_node>>> nodes;
  std::vector<PendingEvent> pending;
  std::map<x3d_listener_id, Listener> listeners;
  x3d_listener_id nextListener = 1;
  std::unordered_set<uint32_t> liveItems;
  // Destroy the native observer before its captured session state.
  std::unique_ptr<sdk::RuntimeSession> runtime;
};

struct x3d_mesh {
  runtime::extract::MeshRef source;
  std::vector<float> positions;
  std::vector<float> normals;
};

struct x3d_delta {
  sdk::RenderDelta changes;
};

namespace {

thread_local char lastError[1024]{};

x3d_status fail(x3d_status status, const char *message) noexcept {
  std::snprintf(lastError, sizeof lastError, "%s", message);
  return status;
}

template <class F>
x3d_status boundary(F &&fn, x3d_status runtimeError = X3D_ERR_INTERNAL) noexcept {
  try {
    fn();
    lastError[0] = '\0';
    return X3D_OK;
  } catch (const Error &e) {
    return fail(e.status, e.message);
  } catch (const x3d::ParseResourceLimitError &e) {
    return fail(X3D_ERR_LIMIT, e.what());
  } catch (const std::bad_alloc &e) {
    return fail(X3D_ERR_MEMORY, e.what());
  } catch (const std::length_error &e) {
    return fail(X3D_ERR_LIMIT, e.what());
  } catch (const std::runtime_error &e) {
    return fail(runtimeError, e.what());
  } catch (const std::exception &e) {
    return fail(X3D_ERR_INTERNAL, e.what());
  } catch (...) {
    return fail(X3D_ERR_INTERNAL, "unexpected exception");
  }
}

template <class T> T &required(T *pointer) {
  require(pointer, X3D_ERR_ARGUMENT, "required pointer is null");
  return *pointer;
}

template <class T> T &output(T *pointer) {
  auto &value = required(pointer);
  value = {};
  return value;
}

void checkThread(const x3d_session &session) {
  require(session.thread == std::this_thread::get_id(), X3D_ERR_THREAD,
          "session belongs to another thread");
}

template <class Session> Session &checkedSession(Session *pointer) {
  auto &session = required(pointer);
  checkThread(session);
  require(!session.failed, X3D_ERR_SESSION_FAILED, "session failed and must be destroyed");
  return session;
}

void requireIdle(const x3d_session &session) {
  require(!session.busy, X3D_ERR_BUSY, "session is already advancing or extracting");
}

// A failed SDK advance/extraction can leave partial native state.
class SessionOperation {
public:
  explicit SessionOperation(x3d_session &session) : session_(session) {
    requireIdle(session_);
    session_.busy = true;
  }

  ~SessionOperation() {
    session_.failed = !completed_;
    session_.busy = false;
  }

  void complete() { completed_ = true; }

private:
  x3d_session &session_;
  bool completed_ = false;
};

sdk::Encoding parseEncoding(x3d_encoding encoding) {
  switch (encoding) {
  case X3D_ENCODING_AUTO: return sdk::Encoding::Unknown;
  case X3D_ENCODING_XML: return sdk::Encoding::XML;
  case X3D_ENCODING_CLASSIC: return sdk::Encoding::ClassicVRML;
  case X3D_ENCODING_JSON: return sdk::Encoding::JSON;
  default: throw Error{X3D_ERR_ARGUMENT, "unknown input encoding"};
  }
}

std::string serialize(const sdk::X3DDocument &doc, x3d_encoding encoding) {
  switch (encoding) {
  case X3D_ENCODING_XML: return sdk::XmlWriter{}.writeDocument(doc);
  case X3D_ENCODING_CLASSIC: return sdk::VrmlWriter{}.writeDocument(doc);
  case X3D_ENCODING_JSON: return sdk::JsonWriter{}.writeDocument(doc);
  default: throw Error{X3D_ERR_ARGUMENT, "output requires XML, ClassicVRML, or JSON"};
  }
}

void validateRoutes(sdk::Scene scene, std::vector<x3d_diagnostics::Entry> &out) {
  sdk::X3DExecutionContext context(scene.authorFields);
  const auto result = runtime::buildRoutes(scene, context);
  std::unordered_set<std::string> imported;
  for (const auto &entry : scene.imports)
    imported.insert(entry.as.empty() ? entry.importedDEF : entry.as);
  auto routeName = [](const sdk::Route &route) {
    return "ROUTE " + route.fromNode + "." + route.fromField + " TO " +
           route.toNode + "." + route.toField;
  };
  auto error = [&](std::string message) {
    out.push_back({X3D_DIAGNOSTIC_ROUTE, X3D_DIAGNOSTIC_ERROR, std::move(message)});
  };
  for (const auto &route : scene.routes) {
    if (route.binding != sdk::Route::Binding::DefNames) continue;
    if (route.from.expired() && !imported.contains(route.fromNode))
      error(routeName(route) + ": unknown DEF '" + route.fromNode + "'");
    if (route.to.expired() && !imported.contains(route.toNode))
      error(routeName(route) + ": unknown DEF '" + route.toNode + "'");
  }
  for (const auto &entry : result.rejected) {
    using Scope = sdk::RouteError::Scope;
    auto where = entry.scope == Scope::Scene
        ? routeName(scene.routes.at(entry.index))
        : std::string(entry.scope == Scope::ProtoBody ? "PROTO ROUTE #" : "Inline ROUTE #") +
              std::to_string(entry.index);
    error(std::move(where) + ": " + entry.reason);
  }
}

std::shared_ptr<sdk::X3DNode> resolve(const x3d_session &session, const x3d_node &handle) {
  auto node = handle.node.lock();
  if (node && session.runtime->scene().resolve(handle.def) == node) return node;
  return {};
}

std::shared_ptr<sdk::X3DNode> checkedNode(const x3d_session &session, const x3d_node *pointer) {
  const auto &handle = required(pointer);
  require(handle.session == &session, X3D_ERR_ARGUMENT, "node belongs to another session");
  auto node = resolve(session, handle);
  require(bool(node), X3D_ERR_DETACHED, "DEF binding has been detached");
  return node;
}

FieldInfo findField(const x3d_session &session, const sdk::X3DNode &node, const char *name) {
  require(name && *name, X3D_ERR_ARGUMENT, "field name is empty");
  for (const auto &field : node.fields())
    if (field.x3dName == name) return field;
  for (auto &field : session.runtime->context().authorFields().authorFields(node))
    if (field.x3dName == name) return std::move(field);
  throw Error{X3D_ERR_NOT_FOUND, "unknown field"};
}

void notifyListeners(x3d_session &session, const runtime::FieldAddress &address) {
  if (!session.busy || session.listeners.empty()) return;
  const auto last = session.listeners.rbegin()->first;
  std::optional<x3d_field_value> payload;
  for (auto it = session.listeners.begin();
       it != session.listeners.end() && it->first <= last;) {
    const auto id = it->first;
    const auto &listener = it->second;
    if (listener.field == address.field &&
        resolve(session, *listener.node).get() == address.node) {
      if (!payload) {
        payload.emplace(x3d::c_api::readValue(
            findField(session, *address.node, address.field.c_str()), *address.node));
      }
      const auto view = payload->view();
      listener.callback(listener.user, listener.node, address.field.c_str(), &view);
    }
    // Callbacks can remove their own registration or another registration.
    it = session.listeners.upper_bound(id);
  }
}

x3d_status queueInput(x3d_session *pointer, const x3d_node *handle, const char *name,
                      const x3d_value *value, bool event) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    const auto node = checkedNode(session, handle);
    auto field = findField(session, *node, name);
    require(field.isWritable() &&
                (field.access == AccessType::InputOutput ||
                 (event && field.access == AccessType::InputOnly)),
            X3D_ERR_NOT_WRITABLE, "field does not accept this kind of host input");
    auto input = x3d::c_api::copyInput(field.type, required(value));
    session.pending.push_back({handle, std::move(field.x3dName), std::move(input)});
  });
}

x3d_status extract(x3d_session *pointer, x3d_delta **out, bool snapshot) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    requireIdle(session);
    auto delta = std::make_unique<x3d_delta>();
    SessionOperation operation(session);
    delta->changes = snapshot ? session.runtime->fullSnapshot() : session.runtime->delta();
    if (snapshot) session.liveItems.clear();
    for (const auto id : delta->changes.removed) session.liveItems.erase(id);
    session.liveItems.insert(delta->changes.added.begin(), delta->changes.added.end());
    result = delta.release();
    operation.complete();
  });
}

const sdk::RenderItem &checkedItem(const x3d_session &session, uint32_t id) {
  require(session.liveItems.contains(id), X3D_ERR_NOT_FOUND, "render item is not live");
  return session.runtime->extractor().item(id);
}

std::vector<float> flatten(const std::vector<x3d::core::SFVec3f> &source) {
  std::vector<float> result;
  require(source.size() <= result.max_size() / 3, X3D_ERR_LIMIT, "mesh exceeds the array size limit");
  result.reserve(source.size() * 3);
  for (const auto &vertex : source) result.insert(result.end(), {vertex.x, vertex.y, vertex.z});
  return result;
}

x3d_topology topology(sdk::Topology value) {
  switch (value) {
  case sdk::Topology::Triangles: return X3D_TRIANGLES;
  case sdk::Topology::Lines: return X3D_LINES;
  case sdk::Topology::Points: return X3D_POINTS;
  }
  throw Error{X3D_ERR_INTERNAL, "unknown mesh topology"};
}

} // namespace

extern "C" {

uint32_t x3d_abi_version(void) { return X3D_C_API_VERSION; }
const char *x3d_last_error(void) { return lastError; }

x3d_status x3d_doc_load_file(const char *path, x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    require(path && *path, X3D_ERR_ARGUMENT, "file path is empty");
    auto doc = sdk::parseFile(path);
    auto base = std::filesystem::path(path).parent_path().string();
    result = new x3d_doc{std::move(doc), std::move(base)};
  }, X3D_ERR_PARSE);
}

x3d_status x3d_doc_load_memory(const char *data, size_t size, x3d_encoding encoding,
                               const char *base_dir, x3d_doc **out) {
  return boundary([&] {
    auto &result = output(out);
    require(data && size, X3D_ERR_ARGUMENT, "document bytes are empty");
    const auto hint = parseEncoding(encoding);
    require(size <= x3d::codec::ParseLimits{}.maxInputBytes, X3D_ERR_LIMIT,
            "document exceeds the input byte limit");
    std::string base = base_dir ? base_dir : "";
    auto doc = sdk::parseDocument(std::string(data, size), hint, base);
    result = new x3d_doc{std::move(doc), std::move(base)};
  }, X3D_ERR_PARSE);
}

void x3d_doc_free(x3d_doc *doc) { delete doc; }

x3d_status x3d_doc_write(const x3d_doc *doc, x3d_encoding encoding, x3d_buffer *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto text = serialize(required(doc).document, encoding);
    auto *data = static_cast<char *>(std::malloc(text.size() + 1));
    if (!data) throw std::bad_alloc();
    std::memcpy(data, text.c_str(), text.size() + 1);
    result = {data, text.size()};
  });
}

void x3d_buffer_free(x3d_buffer *buffer) {
  if (!buffer) return;
  std::free(buffer->data);
  *buffer = {};
}

x3d_status x3d_doc_validate(const x3d_doc *pointer, x3d_diagnostics **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &doc = required(pointer).document;
    auto diagnostics = std::make_unique<x3d_diagnostics>();
    auto &entries = diagnostics->entries;
    for (const auto &warning : doc.rangeWarnings)
      entries.push_back({X3D_DIAGNOSTIC_RANGE, X3D_DIAGNOSTIC_WARNING, warning.message()});
    for (const auto &warning : doc.protoWarnings)
      entries.push_back({X3D_DIAGNOSTIC_PROTO, X3D_DIAGNOSTIC_WARNING,
                         warning.instanceName + ": " + warning.detail});
    for (const auto &warning : doc.inlineWarnings)
      entries.push_back({X3D_DIAGNOSTIC_INLINE, X3D_DIAGNOSTIC_WARNING,
                         warning.inlineDEF.empty() ? warning.detail
                             : "Inline DEF=" + warning.inlineDEF + ": " + warning.detail});
    for (const auto &warning : doc.readerWarnings) {
      const bool version = warning.kind == runtime::ReaderWarning::Kind::Version;
      entries.push_back({
          version ? X3D_DIAGNOSTIC_VERSION : X3D_DIAGNOSTIC_READER,
          version ? X3D_DIAGNOSTIC_ERROR : X3D_DIAGNOSTIC_WARNING, warning.detail});
    }
    validateRoutes(doc.scene, entries);
    result = diagnostics.release();
  });
}

x3d_status x3d_diagnostics_count(const x3d_diagnostics *diagnostics, size_t *out) {
  return boundary([&] { output(out) = required(diagnostics).entries.size(); });
}

x3d_status x3d_diagnostics_get(const x3d_diagnostics *diagnostics, size_t index,
                               x3d_diagnostic *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &entries = required(diagnostics).entries;
    require(index < entries.size(), X3D_ERR_NOT_FOUND, "diagnostic index is out of range");
    const auto &entry = entries[index];
    result = {entry.category, entry.severity, entry.message.c_str()};
  });
}

void x3d_diagnostics_free(x3d_diagnostics *diagnostics) { delete diagnostics; }

x3d_status x3d_session_create(x3d_doc **doc, x3d_session **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &source = required(doc);
    required(source);
    std::unique_ptr<x3d_doc> consumed(std::exchange(source, nullptr));
    auto session = std::make_unique<x3d_session>();
    sdk::SessionOptions options;
    options.baseUrl = std::move(consumed->baseDir);
    options.inlineResolver = x3d::codec::localFileInlineResolver;
    session->runtime = sdk::RuntimeSession::create(std::move(consumed->document), std::move(options));
    session->runtime->context().addFieldWriteListener(
        [state = session.get()](const runtime::FieldAddress &address) {
          notifyListeners(*state, address);
        });
    result = session.release();
  });
}

x3d_status x3d_session_tick(x3d_session *pointer, double now_seconds) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    requireIdle(session);
    require(std::isfinite(now_seconds) && (!session.lastTick || now_seconds >= *session.lastTick),
            X3D_ERR_ARGUMENT, "tick time must be finite and nondecreasing");
    // The native queue addresses raw nodes. Keep the resolved destinations
    // alive through the drain, including if one is detached during this tick.
    std::vector<std::shared_ptr<sdk::X3DNode>> keepAlive;
    keepAlive.reserve(session.pending.size());
    SessionOperation operation(session);
    auto pending = std::exchange(session.pending, {});
    for (auto &entry : pending) {
      if (auto node = resolve(session, *entry.node)) {
        session.runtime->context().postEvent(node.get(), entry.field, std::move(entry.value));
        keepAlive.push_back(std::move(node));
      }
    }
    session.runtime->tick(now_seconds);
    session.lastTick = now_seconds;
    operation.complete();
  });
}

x3d_status x3d_session_destroy(x3d_session *session) {
  return boundary([&] {
    if (!session) return;
    checkThread(*session);
    requireIdle(*session);
    delete session;
  });
}

x3d_status x3d_session_find_def(x3d_session *pointer, const char *def_name, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    require(def_name && *def_name, X3D_ERR_ARGUMENT, "DEF name is empty");
    auto node = session.runtime->scene().resolve(def_name);
    require(bool(node), X3D_ERR_NOT_FOUND, "unknown DEF name");
    auto &handles = session.nodes[def_name];
    if (handles.empty() || handles.back()->node.lock() != node)
      handles.push_back(std::make_unique<x3d_node>(x3d_node{&session, def_name, node}));
    result = handles.back().get();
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
    auto info = findField(session, *node, field);
    require(info.access == AccessType::InputOutput || info.access == AccessType::OutputOnly,
            X3D_ERR_NOT_READABLE, "listeners require inputOutput or outputOnly fields");
    x3d::c_api::checkReadable(info);
    require(session.nextListener != 0, X3D_ERR_LIMIT, "listener ID space is exhausted");
    session.listeners.emplace(session.nextListener,
        x3d_session::Listener{handle, std::move(info.x3dName), callback, user});
    result = session.nextListener++;
  });
}

x3d_status x3d_session_remove_field_listener(x3d_session *pointer, x3d_listener_id id) {
  return boundary([&] {
    auto &session = checkedSession(pointer);
    require(session.listeners.erase(id) != 0, X3D_ERR_NOT_FOUND, "unknown listener ID");
  });
}

x3d_status x3d_session_snapshot(x3d_session *session, x3d_delta **out) {
  return extract(session, out, true);
}

x3d_status x3d_session_delta(x3d_session *session, x3d_delta **out) {
  return extract(session, out, false);
}

x3d_status x3d_delta_view(const x3d_delta *delta, x3d_render_changes *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &d = required(delta).changes;
    auto ids = [](const auto &v) -> x3d_item_ids { return {v.data(), v.size()}; };
    result = {ids(d.added), ids(d.removed), ids(d.updatedTransform), ids(d.updatedGeometry),
              ids(d.updatedSkinPose), ids(d.updatedMaterial),
              d.cameraChanged, d.backgroundChanged, d.fogChanged, d.lightsChanged};
  });
}

void x3d_delta_free(x3d_delta *delta) { delete delta; }

x3d_status x3d_session_item_count(const x3d_session *pointer, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    result = checkedSession(pointer).liveItems.size();
  });
}

x3d_status x3d_session_item_transform(const x3d_session *pointer, uint32_t id, float world[16]) {
  return boundary([&] {
    require(world, X3D_ERR_ARGUMENT, "transform buffer is null");
    const auto &item = checkedItem(checkedSession(pointer), id);
    std::copy(item.worldTransform.m.begin(), item.worldTransform.m.end(), world);
  });
}

x3d_status x3d_session_item_mesh(const x3d_session *pointer, uint32_t id, x3d_mesh **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &item = checkedItem(checkedSession(pointer), id);
    require(bool(item.mesh), X3D_ERR_NOT_FOUND, "render item has no mesh");
    auto mesh = std::make_unique<x3d_mesh>();
    mesh->source = item.mesh;
    mesh->positions = flatten(item.mesh->positions);
    if (item.mesh->hasNormals && item.mesh->normals.size() == item.mesh->positions.size())
      mesh->normals = flatten(item.mesh->normals);
    result = mesh.release();
  });
}

x3d_status x3d_mesh_view(const x3d_mesh *pointer, x3d_mesh_data *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &mesh = required(pointer);
    const auto &source = *mesh.source;
    result = {mesh.positions.data(), mesh.normals.empty() ? nullptr : mesh.normals.data(),
              source.indices.data(), source.positions.size(), source.indices.size(),
              topology(source.topology), source.ccw, source.solid};
  });
}

void x3d_mesh_free(x3d_mesh *mesh) { delete mesh; }

} // extern "C"
