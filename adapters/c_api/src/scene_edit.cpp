// Live edits on a running session (ADR-0126). Each call marshals one
// RuntimeSession edit; the scene rules live in runtime/.
#include "c_api_internal.hpp"

#include "X3DParse.hpp"

#include <cstdint>
#include <limits>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <vector>

using namespace x3d::c_api;

namespace {

using Kind = x3d::runtime::SceneEditError::Kind;

x3d_status statusOf(Kind kind) {
  switch (kind) {
  case Kind::UnknownField:
  case Kind::NoNode:
  case Kind::NoRoute: return X3D_ERR_NOT_FOUND;
  case Kind::NotNodeField:
  case Kind::NotRouteable:
  case Kind::TypeMismatch: return X3D_ERR_TYPE;
  case Kind::NotWritable: return X3D_ERR_NOT_WRITABLE;
  case Kind::TooManyRoots: return X3D_ERR_LIMIT;
  case Kind::Occupied:
  case Kind::Contains:
  case Kind::Ambiguous:
  case Kind::Refused: break;
  }
  return X3D_ERR_ARGUMENT;
}

// Run an edit as a session operation. A refused edit (SceneEditError, or an
// OwnedError the edit raised for text that does not parse) changes nothing
// and leaves the session usable; any other failure may have changed part of
// the scene, so it fails the session as a failed tick does.
template <class F> void edit(x3d_session &session, F &&apply) {
  SessionOperation operation(session);
  dropBorrowedText(session);
  try {
    apply();
  } catch (const x3d::runtime::SceneEditError &e) {
    operation.complete();
    throw OwnedError{statusOf(e.kind), e.what()};
  } catch (const OwnedError &) { // refused before any change
    operation.complete();
    throw;
  }
  operation.complete();
}

std::string fieldName(const char *field) { return field ? field : ""; }

// The parent of a slot: NULL for the root nodes, else a node in the scene.
sdk::X3DNode *parentOf(const x3d_session &session, const x3d_node *parent,
                       std::shared_ptr<sdk::X3DNode> &hold) {
  if (!parent) return nullptr;
  hold = checkedNode(session, parent);
  return hold.get();
}

// A node to place, or that an earlier edit of the same batch placed.
std::shared_ptr<sdk::X3DNode> placeable(const x3d_session &session, const x3d_node *node) {
  const auto &handle = required(node);
  require(handle.session == &session, X3D_ERR_ARGUMENT, "node belongs to another session");
  return handle.unplaced ? handle.unplaced : checkedNode(session, node);
}

x3d::runtime::SceneEdit sceneEditOf(const x3d_session &session, const x3d_scene_edit &in) {
  using Edit = x3d::runtime::SceneEdit::Kind;
  const auto optional = [&](const x3d_node *node) {
    return node ? placeable(session, node) : std::shared_ptr<sdk::X3DNode>{};
  };
  x3d::runtime::SceneEdit out;
  out.node = placeable(session, in.node);
  switch (in.kind) {
  case X3D_SCENE_EDIT_INSERT: out.kind = Edit::Insert; break;
  case X3D_SCENE_EDIT_MOVE: out.kind = Edit::Move; break;
  case X3D_SCENE_EDIT_REMOVE: out.kind = Edit::Remove; break;
  case X3D_SCENE_EDIT_REMOVE_ALL: out.kind = Edit::RemoveAll; break;
  case X3D_SCENE_EDIT_ADD_ROUTE: out.kind = Edit::AddRoute; break;
  case X3D_SCENE_EDIT_REMOVE_ROUTE: out.kind = Edit::RemoveRoute; break;
  default: throw OwnedError{X3D_ERR_ARGUMENT, "unknown scene edit kind"};
  }
  if (out.kind == Edit::AddRoute || out.kind == Edit::RemoveRoute) {
    require(in.field && in.to_field, X3D_ERR_ARGUMENT, "field name is null");
    out.field = in.field;
    out.to = placeable(session, in.to);
    out.toField = in.to_field;
    return out;
  }
  if (out.kind == Edit::Insert || out.kind == Edit::Move) {
    out.field = fieldName(in.field);
    out.into = optional(in.into);
    out.before = optional(in.before);
  }
  if (in.has_from && (out.kind == Edit::Move || out.kind == Edit::Remove)) {
    // Clang 14 cannot emplace() a nested struct with default members.
    auto &from = out.from.emplace(x3d::runtime::SceneEdit::From{});
    from.parent = optional(in.from_parent);
    from.field = fieldName(in.from_field);
    if (in.from_index != SIZE_MAX) from.index = in.from_index;
  }
  return out;
}

} // namespace

struct x3d_outline {
  struct Row {
    const x3d_node *node;
    std::string type, def, field, protoName;
    std::size_t index, depth;
    bool hasChildren, entersInline;
  };
  std::vector<Row> rows;
};

extern "C" {

x3d_status x3d_session_outline(const x3d_session *pointer, const x3d_node *const *open, size_t open_count,
                               size_t max_rows, x3d_outline **out, uint8_t *truncated) {
  return boundary([&] {
    if (truncated) *truncated = 0;
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    require(open || !open_count, X3D_ERR_ARGUMENT, "open nodes are null");
    std::unordered_set<const sdk::X3DNode *> nodes;
    for (const auto *handle : std::span(open, open_count)) {
      require(required(handle).session == &session, X3D_ERR_ARGUMENT, "node belongs to another session");
      if (const auto node = resolve(session, *handle)) nodes.insert(node.get());
    }
    auto outline = session.runtime->outline(nodes, max_rows);
    auto list = std::make_unique<x3d_outline>();
    list->rows.reserve(outline.rows.size());
    for (auto &row : outline.rows)
      list->rows.push_back({handleFor(session, row.node), std::string(row.node->nodeTypeName()), row.node->getDEF(),
                            std::move(row.field), std::move(row.protoName), row.index, row.depth, row.hasChildren,
                            row.mountsScene});
    if (truncated) *truncated = outline.truncated;
    result = list.release();
  });
}

x3d_status x3d_outline_count(const x3d_outline *outline, size_t *out) {
  return boundary([&] { output(out) = required(outline).rows.size(); });
}

x3d_status x3d_outline_at(const x3d_outline *outline, size_t index, x3d_outline_row *out, size_t size) {
  return fill(out, size, [&](auto &result) {
    const auto &rows = required(outline).rows;
    require(index < rows.size(), X3D_ERR_NOT_FOUND, "row index is out of range");
    const auto &row = rows[index];
    result = {row.node,         viewOf(row.type),      viewOf(row.def), viewOf(row.field), row.index, row.depth,
              viewOf(row.protoName), row.hasChildren, row.entersInline};
  });
}

void x3d_outline_free(x3d_outline *outline) { delete outline; }

x3d_status x3d_session_child_count(const x3d_session *pointer, const x3d_node *parent,
                                   const char *field, size_t *out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    std::shared_ptr<sdk::X3DNode> hold;
    auto *node = parentOf(session, parent, hold);
    try {
      result = session.runtime->childNodes(node, fieldName(field)).size();
    } catch (const x3d::runtime::SceneEditError &e) {
      throw OwnedError{statusOf(e.kind), e.what()};
    }
  });
}

x3d_status x3d_session_child_at(const x3d_session *pointer, const x3d_node *parent, const char *field,
                             size_t index, const x3d_node **out) {
  return boundary([&] {
    auto &result = output(out);
    const auto &session = checkedSession(pointer);
    std::shared_ptr<sdk::X3DNode> hold;
    auto *node = parentOf(session, parent, hold);
    std::vector<std::shared_ptr<sdk::X3DNode>> nodes;
    try {
      nodes = session.runtime->childNodes(node, fieldName(field));
    } catch (const x3d::runtime::SceneEditError &e) {
      throw OwnedError{statusOf(e.kind), e.what()};
    }
    require(index < nodes.size() && nodes[index], X3D_ERR_NOT_FOUND, "no node at this index");
    result = handleFor(session, nodes[index]);
  });
}

x3d_status x3d_session_children(const x3d_session *pointer, const x3d_node *parent, const char *field,
                                const x3d_node **out, size_t capacity, size_t *count) {
  if (count) *count = 0;
  return boundary([&] {
    auto &total = output(count);
    require(out || capacity == 0, X3D_ERR_ARGUMENT, "out is null");
    const auto &session = checkedSession(pointer);
    std::shared_ptr<sdk::X3DNode> hold;
    auto *node = parentOf(session, parent, hold);
    std::vector<std::shared_ptr<sdk::X3DNode>> nodes;
    try {
      nodes = session.runtime->childNodes(node, fieldName(field));
    } catch (const x3d::runtime::SceneEditError &e) {
      throw OwnedError{statusOf(e.kind), e.what()};
    }
    for (std::size_t i = 0; i < nodes.size() && i < capacity; ++i)
      out[i] = nodes[i] ? handleFor(session, nodes[i]) : nullptr;
    total = nodes.size();
  });
}

x3d_status x3d_session_create_nodes(x3d_session *pointer, const char *text, const x3d_node **out,
                                    size_t capacity, size_t *count) {
  if (count) *count = 0;
  return sessionBoundary(pointer, [&] {
    auto &made = output(count);
    auto &session = checkedSession(pointer);
    require(text != nullptr, X3D_ERR_ARGUMENT, "text is null");
    require(out != nullptr || capacity == 0, X3D_ERR_ARGUMENT, "out is null");
    std::vector<std::shared_ptr<sdk::X3DNode>> roots;
    edit(session, [&] {
      try {
        roots = session.runtime->createNodes(text, session.loadLimits, capacity, &session.createProblems);
      } catch (const x3d::ParseResourceLimitError &e) {
        throw OwnedError{X3D_ERR_LIMIT, e.what()};
      } catch (const std::invalid_argument &e) { // content beyond the scene's profile
        if (dynamic_cast<const x3d::runtime::SceneEditError *>(&e)) throw;
        throw OwnedError{X3D_ERR_PARSE, e.what()};
      } catch (const std::bad_alloc &) {
        throw;
      } catch (const x3d::ParseError &e) {
        throw OwnedError{X3D_ERR_PARSE, e.what(), e.line()};
      } catch (const std::runtime_error &e) { // text that does not parse or has no nodes
        throw OwnedError{X3D_ERR_PARSE, e.what()};
      }
    });
    for (std::size_t i = 0; i < roots.size(); ++i) {
      const auto id = session.runtime->idOf(roots[i]);
      auto &slot = session.anonymous[id];
      if (!slot) slot = std::make_unique<x3d_node>(x3d_node{&session, std::string{}, id, {}});
      slot->unplaced = roots[i];
      out[i] = slot.get();
    }
    made = roots.size();
  });
}

x3d_status x3d_session_create_diagnostics(const x3d_session *pointer, x3d_diagnostics **out) {
  return boundary([&] {
    auto &result = output(out);
    auto list = std::make_unique<x3d_diagnostics>();
    for (const auto &problem : checkedSession(pointer).createProblems)
      list->entries.push_back(problem.isRoute
          ? x3d_diagnostics::Entry{X3D_DIAGNOSTIC_CATEGORY_ROUTE, X3D_DIAGNOSTIC_SEVERITY_ERROR, problem.message, problem.line}
          : x3d_diagnostics::Entry{X3D_DIAGNOSTIC_CATEGORY_READER, X3D_DIAGNOSTIC_SEVERITY_WARNING, problem.message, problem.line});
    result = list.release();
  });
}

x3d_status x3d_session_hints(const x3d_session *pointer, x3d_diagnostics **out) {
  return boundary([&] {
    auto &result = output(out);
    auto list = std::make_unique<x3d_diagnostics>();
    for (auto &hint : sdk::sceneHints(*checkedSession(pointer).runtime))
      list->entries.push_back({X3D_DIAGNOSTIC_CATEGORY_HINT, X3D_DIAGNOSTIC_SEVERITY_HINT, std::move(hint.message), hint.line});
    result = list.release();
  });
}

x3d_status x3d_session_insert(x3d_session *pointer, const x3d_node *parent, const char *field,
                              size_t index, const x3d_node *child) {
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    std::shared_ptr<sdk::X3DNode> hold;
    auto *into = parentOf(session, parent, hold);
    const auto node = placeable(session, child);
    edit(session, [&] { session.runtime->insertNode(into, fieldName(field), index, node); });
    if (child->unplaced && session.runtime->context().sceneNodes().contains(node.get()))
      child->unplaced.reset(); // the scene owns it now
  });
}

x3d_status x3d_session_show_tiles(x3d_session *pointer, const x3d_node *parent,
                                  const x3d_tile_selection *selection) {
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    const auto into = checkedNode(session, &required(parent));
    std::vector<x3d::runtime::ManagedChildren::Entry> entries;
    if (selection)
      for (const auto &content : selection->selected.contents)
        entries.push_back({content, [&content] { return x3d::tiles::placedDocumentOf(*content); }});
    edit(session, [&] { session.tiles[parent->id].show(*session.runtime, *into, entries); });
    if (!selection) session.tiles.erase(parent->id);
  });
}

x3d_status x3d_session_remove(x3d_session *pointer, const x3d_node *parent, const char *field,
                              size_t index) {
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    std::shared_ptr<sdk::X3DNode> hold;
    auto *from = parentOf(session, parent, hold);
    edit(session, [&] { (void)session.runtime->removeNode(from, fieldName(field), index); });
  });
}

x3d_status x3d_session_add_route(x3d_session *pointer, const x3d_node *from, const char *from_field,
                                 const x3d_node *to, const char *to_field) {
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    const auto source = checkedNode(session, from);
    const auto sink = checkedNode(session, to);
    require(from_field && to_field, X3D_ERR_ARGUMENT, "field name is null");
    edit(session, [&] { session.runtime->addRoute(source.get(), from_field, sink.get(), to_field); });
  });
}

x3d_status x3d_session_remove_route(x3d_session *pointer, const x3d_node *from, const char *from_field,
                                    const x3d_node *to, const char *to_field) {
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    const auto source = checkedNode(session, from);
    const auto sink = checkedNode(session, to);
    require(from_field && to_field, X3D_ERR_ARGUMENT, "field name is null");
    edit(session, [&] { session.runtime->removeRoute(source.get(), from_field, sink.get(), to_field); });
  });
}

x3d_status x3d_session_edit(x3d_session *pointer, const x3d_scene_edit *edits, size_t count, size_t *failed) {
  if (failed) *failed = count;
  return sessionBoundary(pointer, [&] {
    auto &session = checkedSession(pointer);
    require(edits || !count, X3D_ERR_ARGUMENT, "edits are null");
    std::vector<x3d::runtime::SceneEdit> list;
    std::vector<const x3d_node *> placed;
    const auto at = [&](std::size_t index) { if (failed) *failed = index; };
    for (std::size_t i = 0; i < count; ++i) {
      at(i);
      const auto given = givenAt(edits, i);
      list.push_back(sceneEditOf(session, given));
      if (given.node->unplaced) placed.push_back(given.node);
    }
    at(count);
    edit(session, [&] {
      try {
        (void)session.runtime->editScene(list);
      } catch (const x3d::runtime::SceneEditError &e) {
        at(e.edit);
        throw;
      }
    });
    for (const auto *handle : placed)
      if (session.runtime->context().sceneNodes().contains(handle->unplaced.get()))
        handle->unplaced.reset(); // the scene owns it now
  });
}

x3d_status x3d_session_write(x3d_session *pointer, const x3d_node *node, x3d_encoding encoding, uint64_t max_bytes,
                             x3d_buffer *out, x3d_diagnostics **omitted) {
  if (omitted) *omitted = nullptr;
  return sessionBoundary(pointer, [&] {
    auto &result = output(out);
    auto &session = checkedSession(pointer);
    requireIdle(session);
    std::shared_ptr<sdk::X3DNode> at;
    if (node) at = checkedNode(session, node);
    const auto format = parseEncoding(encoding);
    require(format != sdk::Encoding::Unknown, X3D_ERR_ARGUMENT, "the encoding is XML, CLASSIC or JSON");
    const std::size_t room = max_bytes && max_bytes < SIZE_MAX ? static_cast<std::size_t>(max_bytes) : SIZE_MAX;
    std::vector<std::string> left;
    std::string text;
    try {
      text = session.runtime->writeScene(format, at, &left, room);
    } catch (const std::invalid_argument &e) {
      throw OwnedError{X3D_ERR_ARGUMENT, e.what()};
    }
    auto list = std::make_unique<x3d_diagnostics>();
    for (auto &one : left) list->entries.push_back({X3D_DIAGNOSTIC_CATEGORY_OMITTED, X3D_DIAGNOSTIC_SEVERITY_WARNING, std::move(one)});
    result = ownedBuffer(text);
    if (omitted) *omitted = list.release();
  });
}

} // extern "C"
