// Walking and editing a running session through the C ABI (ADR-0126).
#include "doctest/doctest.h"
#include "c_api_test_calls.hpp"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

TEST_SUITE_BEGIN("c_api_scene_edit");

namespace {

x3d_session *start(const char *xml) {
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml, std::strlen(xml), X3D_ENCODING_XML, "", nullptr, nullptr, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  return session;
}

x3d_render_changes changes(x3d_session *session, x3d_delta *&delta) {
  REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes frame{};
  REQUIRE(x3d_delta_view(delta, &frame, sizeof frame) == X3D_OK);
  return frame;
}

const char kWorld[] = R"(<X3D profile="Full" version="4.1"><Scene>
  <Group DEF="Root"><Shape DEF="Existing"><Box/></Shape></Group>
  <TimeSensor DEF="Clock" loop="true" cycleInterval="1"/>
  <Transform DEF="Mover"/>
  </Scene></X3D>)";

} // namespace

TEST_CASE("C API walks a running scene and places, moves and removes created nodes") {
  x3d_session *session = start(kWorld);
  const x3d_node *root = nullptr;
  REQUIRE(x3d_session_find_def(session, "Root", &root) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_session_child_count(session, nullptr, nullptr, &count) == X3D_OK);
  CHECK(count == 3);
  const x3d_node *first = nullptr;
  REQUIRE(x3d_session_child_at(session, nullptr, nullptr, 0, &first) == X3D_OK);
  CHECK(first == root);
  const x3d_node *roots[3] = {};
  REQUIRE(x3d_session_children(session, nullptr, nullptr, roots, 1, &count) == X3D_OK);
  CHECK(count == 3);
  CHECK((roots[0] == root && !roots[1]));
  REQUIRE(x3d_session_children(session, nullptr, nullptr, roots, 3, &count) == X3D_OK);
  for (size_t i = 0; i < 3; ++i) {
    const x3d_node *at = nullptr;
    CHECK(x3d_session_child_at(session, nullptr, nullptr, i, &at) == X3D_OK);
    CHECK(roots[i] == at);
  }
  CHECK(x3d_session_children(session, root, "nope", roots, 3, &count) == X3D_ERR_NOT_FOUND);
  CHECK(count == 0);
  CHECK(x3d_session_children(session, nullptr, nullptr, nullptr, 1, &count) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_child_count(session, root, "children", &count) == X3D_OK);
  CHECK(count == 1);
  const x3d_node *shape = nullptr;
  REQUIRE(x3d_session_child_at(session, root, "children", 0, &shape) == X3D_OK);
  const x3d_node *box = nullptr;
  REQUIRE(x3d_session_child_at(session, shape, "geometry", 0, &box) == X3D_OK);
  x3d_string type{};
  REQUIRE(x3d_session_node_type(session, box, &type) == X3D_OK);
  CHECK(std::string(type.data, type.size) == "Box");
  CHECK(x3d_session_child_at(session, shape, "geometry", 1, &box) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_child_count(session, shape, "nope", &count) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_child_count(session, shape, "bboxSize", &count) == X3D_ERR_TYPE);

  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);

  const x3d_node *made[2] = {};
  CHECK(x3d_session_create_nodes(session, "<Shape/><Shape/>", made, 1, &count) == X3D_ERR_LIMIT);
  CHECK(count == 0);
  REQUIRE(x3d_session_create_nodes(session, R"(<Transform translation="3 0 0">
      <Shape><Sphere/></Shape></Transform>)", made, 2, &count) == X3D_OK);
  REQUIRE(count == 1);
  // Not placed yet: only x3d_session_insert takes it.
  CHECK(x3d_session_node_type(session, made[0], &type) == X3D_ERR_DETACHED);
  CHECK(x3d_session_child_count(session, made[0], "children", &count) == X3D_ERR_DETACHED);

  REQUIRE(x3d_session_insert(session, root, nullptr, SIZE_MAX, made[0]) == X3D_OK);
  REQUIRE(x3d_session_node_type(session, made[0], &type) == X3D_OK);
  CHECK(std::string(type.data, type.size) == "Transform");
  const x3d_node *placed = nullptr;
  REQUIRE(x3d_session_child_at(session, root, "children", 1, &placed) == X3D_OK);
  CHECK(placed == made[0]);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  auto frame = changes(session, delta);
  CHECK(frame.added.count >= 1);
  x3d_delta_free(delta);

  // Move: insert at the new place (shared), then remove the old placement.
  REQUIRE(x3d_session_insert(session, nullptr, nullptr, 0, made[0]) == X3D_OK);
  REQUIRE(x3d_session_remove(session, root, "children", 1) == X3D_OK);
  REQUIRE(x3d_session_child_at(session, nullptr, nullptr, 0, &placed) == X3D_OK);
  CHECK(placed == made[0]);
  REQUIRE(x3d_session_remove(session, nullptr, nullptr, 0) == X3D_OK);
  CHECK(x3d_session_node_type(session, made[0], &type) == X3D_ERR_DETACHED);
  CHECK(x3d_session_insert(session, root, nullptr, 0, made[0]) == X3D_ERR_DETACHED);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  frame = changes(session, delta);
  CHECK(frame.removed.count >= 1);
  CHECK(frame.replacement == X3D_REPLACEMENT_NODE_EDIT); // two child lists in one tick
  x3d_delta_free(delta);

  // Refusals change nothing and leave the session usable.
  REQUIRE(x3d_session_create_nodes(session, "<Box/>", made, 2, &count) == X3D_OK);
  CHECK(x3d_session_insert(session, shape, "geometry", 0, made[0]) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_insert(session, shape, "nope", 0, made[0]) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_insert(session, shape, "bboxSize", 0, made[0]) == X3D_ERR_TYPE);
  CHECK(x3d_session_insert(session, shape, "metadata", 0, root) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_remove(session, root, "children", 9) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_create_nodes(session, "<Shape>\n<Nope/>\n</Box>", made, 2, &count) == X3D_ERR_PARSE);
  CHECK(x3d_last_error_line() == 3);
  CHECK(x3d_session_create_nodes(session, "   ", made, 2, &count) == X3D_ERR_PARSE);
  CHECK(x3d_session_insert(session, root, "children", 0, made[0]) == X3D_ERR_ARGUMENT); // a Box
  REQUIRE(x3d_session_child_count(session, root, "children", &count) == X3D_OK);
  CHECK(count == 1);
  CHECK(x3d_session_tick(session, 3) == X3D_OK);

  // What a text lost, until the next one is made.
  const auto lost = [&](const char *text) {
    std::vector<x3d_diagnostic_category> kinds;
    x3d_diagnostics *found = nullptr;
    REQUIRE(x3d_session_create_nodes(session, text, made, 2, &count) == X3D_OK);
    REQUIRE(x3d_session_create_diagnostics(session, &found) == X3D_OK);
    size_t problems = 0;
    REQUIRE(x3d_diagnostics_count(found, &problems) == X3D_OK);
    for (size_t i = 0; i < problems; ++i) {
      x3d_diagnostic one{};
      REQUIRE(x3d_diagnostics_at(found, i, &one, sizeof one) == X3D_OK);
      CHECK(one.message[0] != 0);
      CHECK(one.line == 1);
      kinds.push_back(one.category);
    }
    x3d_diagnostics_free(found);
    return kinds;
  };
  using Kinds = std::vector<x3d_diagnostic_category>;
  CHECK(lost("<Group DEF='G'><Nope/></Group>"
             "<Transform DEF='T'><ROUTE fromNode='G' fromField='visible' toNode='T' toField='scale'/></Transform>") ==
        Kinds{X3D_DIAGNOSTIC_CATEGORY_READER, X3D_DIAGNOSTIC_CATEGORY_ROUTE});
  CHECK(lost("<Group/>").empty());
  CHECK(x3d_session_create_diagnostics(session, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a DEF name finds no node that left the scene") {
  x3d_session *s = start("<X3D profile='Full' version='4.0'><Scene>"
                         "<Group DEF='Root'><Transform DEF='Lamp'><Group DEF='Shade'/></Transform></Group>"
                         "</Scene></X3D>");
  const x3d_node *root = nullptr, *lamp = nullptr, *found = nullptr;
  REQUIRE(x3d_session_find_def(s, "Root", &root) == X3D_OK);
  REQUIRE(x3d_session_find_def(s, "Lamp", &lamp) == X3D_OK);
  REQUIRE(x3d_session_find_path(s, "Lamp", &found) == X3D_OK);
  REQUIRE(x3d_session_remove(s, root, "children", 0) == X3D_OK);
  const float at[3] = {1, 2, 3};
  const x3d_value value{X3D_SFVEC3F, 1, at};
  CHECK(x3d_session_set_field(s, lamp, "translation", &value) == X3D_ERR_DETACHED);
  for (const char *name : {"Lamp", "Shade"}) {
    CHECK(x3d_session_find_path(s, name, &found) == X3D_ERR_NOT_FOUND);
    CHECK(x3d_session_find_def(s, name, &found) == X3D_ERR_NOT_FOUND);
    CHECK(std::string(x3d_last_error()) == "no node has the DEF name '" + std::string(name) + "'");
  }
  CHECK(x3d_session_destroy(s) == X3D_OK);
}

TEST_CASE("C session: hints name valid content without effect") {
  x3d_session *session = start(R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Sphere/></Shape><TimeSensor DEF="Clock" loop="true"/></Scene></X3D>)");
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_diagnostics *found = nullptr;
  REQUIRE(x3d_session_hints(session, &found) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(found, &count) == X3D_OK);
  REQUIRE(count == 1);
  x3d_diagnostic one{};
  REQUIRE(x3d_diagnostics_at(found, 0, &one, sizeof one) == X3D_OK);
  CHECK(one.category == X3D_DIAGNOSTIC_CATEGORY_HINT);
  CHECK(one.severity == X3D_DIAGNOSTIC_SEVERITY_HINT);
  CHECK(one.line == 2);
  CHECK(std::string(one.message).find("Clock") != std::string::npos);
  x3d_diagnostics_free(found);
  CHECK(x3d_session_hints(session, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C feed: the item order places a late placement where a snapshot lists it") {
  x3d_session *session = start(R"(<X3D profile="Full" version="4.1"><Scene>
    <Switch DEF="S" whichChoice="-1"><Shape><Box/></Shape></Switch>
    <Shape><Sphere/></Shape><Shape><Cone/></Shape></Scene></X3D>)");
  size_t count = 9;
  REQUIRE(x3d_session_item_order(session, nullptr, 0, &count) == X3D_OK);
  CHECK(count == 0); // nothing extracted yet
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  x3d_delta *delta = nullptr;
  auto frame = changes(session, delta);
  REQUIRE(frame.added.count == 2);
  const std::vector<uint32_t> before(frame.added.data, frame.added.data + 2);
  x3d_delta_free(delta);
  uint32_t order[4] = {99, 99, 99, 99};
  REQUIRE(x3d_session_item_order(session, order, 4, &count) == X3D_OK);
  REQUIRE(count == 2);
  CHECK(std::vector<uint32_t>(order, order + 2) == before);

  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "S", &node) == X3D_OK);
  const int32_t choice = 0;
  const x3d_value value{X3D_SFINT32, 1, &choice};
  REQUIRE(x3d_session_set_field(session, node, "whichChoice", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  frame = changes(session, delta);
  REQUIRE(frame.added.count == 1);
  const uint32_t late = frame.added.data[0];
  x3d_delta_free(delta);
  REQUIRE(x3d_session_item_order(session, order, 1, &count) == X3D_OK);
  CHECK(count == 3); // a short buffer gets what fits
  CHECK(order[0] == late);
  CHECK(order[1] == before[1]);
  REQUIRE(x3d_session_item_order(session, order, 4, &count) == X3D_OK);
  CHECK(std::vector<uint32_t>(order, order + 3) == std::vector<uint32_t>{late, before[0], before[1]});
  CHECK(x3d_session_item_order(session, nullptr, 1, &count) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API adds and removes ROUTEs, and created text keeps its own") {
  x3d_session *session = start(kWorld);
  const x3d_node *clock = nullptr, *mover = nullptr, *root = nullptr;
  REQUIRE(x3d_session_find_def(session, "Clock", &clock) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Mover", &mover) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Root", &root) == X3D_OK);
  CHECK(x3d_session_add_route(session, clock, "fraction_changed", mover, "set_translation") == X3D_ERR_TYPE);
  CHECK(x3d_session_add_route(session, clock, "nope", mover, "set_translation") == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_add_route(session, clock, "isActive", clock, "cycleTime") == X3D_ERR_TYPE);
  CHECK(x3d_session_remove_route(session, clock, "isActive", mover, "visible") == X3D_ERR_NOT_FOUND);
  REQUIRE(x3d_session_add_route(session, clock, "isActive", mover, "visible") == X3D_OK);
  REQUIRE(x3d_session_remove_route(session, clock, "isActive", mover, "set_visible") == X3D_OK);

  const x3d_node *made[4] = {};
  size_t count = 0;
  REQUIRE(x3d_session_create_nodes(session, R"(<TimeSensor DEF="T" loop="true" cycleInterval="1"/>
      <PositionInterpolator DEF="P" key="0 1" keyValue="0 0 0 10 0 0"/>
      <Transform DEF="Moved"/>
      <ROUTE fromNode="T" fromField="fraction_changed" toNode="P" toField="set_fraction"/>
      <ROUTE fromNode="P" fromField="value_changed" toNode="Moved" toField="set_translation"/>)",
                                   made, 4, &count) == X3D_OK);
  REQUIRE(count == 3);
  CHECK(x3d_session_add_route(session, made[0], "isActive", mover, "visible") == X3D_ERR_DETACHED);
  for (size_t i = 0; i < count; ++i)
    REQUIRE(x3d_session_insert(session, root, "children", SIZE_MAX, made[i]) == X3D_OK);
  // The text's DEF names stay local to it.
  const x3d_node *named = nullptr;
  CHECK(x3d_session_find_def(session, "Moved", &named) == X3D_ERR_NOT_FOUND);
  REQUIRE(x3d_session_tick(session, 10) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 10.5) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, made[2], "translation", &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  CHECK(static_cast<const float *>(view.data)[0] == doctest::Approx(5));
  x3d_field_value_free(value);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API takes a list of edits whole or not at all") {
  x3d_session *s = start(R"(<X3D profile="Full" version="4.1"><Scene>
    <Group DEF="A"><Transform DEF="T"><TimeSensor DEF="Clock" loop="true" cycleInterval="10"/></Transform></Group>
    <Group DEF="B"/><Viewpoint DEF="V"/></Scene></X3D>)");
  const auto named = [&](const char *def) {
    const x3d_node *node = nullptr;
    REQUIRE(x3d_session_find_def(s, def, &node) == X3D_OK);
    return node;
  };
  const auto below = [&](const x3d_node *parent) {
    size_t count = 0;
    REQUIRE(x3d_session_child_count(s, parent, "children", &count) == X3D_OK);
    return count;
  };
  const auto make = [](x3d_scene_edit_kind kind, const x3d_node *node) {
    x3d_scene_edit edit{};
    edit.struct_size = sizeof edit;
    edit.kind = kind;
    edit.node = node;
    return edit;
  };
  const auto *a = named("A"), *b = named("B"), *t = named("T"), *clock = named("Clock"), *view = named("V");
  REQUIRE(x3d_session_tick(s, 0) == X3D_OK);
  std::vector<std::string> heard;
  x3d_listener_id listener = 0;
  const auto note = [](void *user, const x3d_node *, const char *field, const x3d_value *) {
    static_cast<std::vector<std::string> *>(user)->push_back(field);
  };
  REQUIRE(x3d_session_add_field_listener(s, clock, "isActive", note, &heard, &listener) == X3D_OK);

  const x3d_node *made[2] = {};
  size_t count = 0, failed = 99;
  REQUIRE(x3d_session_create_nodes(s, "<Group/><Shape><Box/></Shape>", made, 2, &count) == X3D_OK);
  x3d_string type{};

  // The second edit is refused, so the first one leaves no trace.
  x3d_scene_edit edits[4] = {make(X3D_SCENE_EDIT_INSERT, made[0]), make(X3D_SCENE_EDIT_INSERT, a)};
  edits[0].into = a;
  edits[1].into = t;
  CHECK(x3d_session_edit(s, edits, 2, &failed) == X3D_ERR_ARGUMENT); // A contains T
  CHECK(failed == 1);
  CHECK(below(a) == 1);
  CHECK(x3d_session_node_type(s, made[0], &type) == X3D_ERR_DETACHED);

  // A created node takes another in the same list, and T moves before it.
  edits[1] = make(X3D_SCENE_EDIT_INSERT, made[1]);
  edits[1].into = made[0];
  edits[0].into = b;
  edits[2] = make(X3D_SCENE_EDIT_MOVE, t);
  edits[2].before = made[0];
  edits[3] = make(X3D_SCENE_EDIT_ADD_ROUTE, clock);
  edits[3].field = "isActive";
  edits[3].to = made[0];
  edits[3].to_field = "visible";
  REQUIRE(x3d_session_edit(s, edits, 4, &failed) == X3D_OK);
  CHECK(failed == 4);
  CHECK(below(a) == 0);
  CHECK(below(b) == 2);
  CHECK(below(made[0]) == 1);
  const x3d_node *first = nullptr;
  REQUIRE(x3d_session_child_at(s, b, "children", 0, &first) == X3D_OK);
  CHECK(first == t);
  CHECK(x3d_session_node_type(s, made[1], &type) == X3D_OK);
  REQUIRE(x3d_session_tick(s, 1) == X3D_OK);
  CHECK(heard.empty()); // the clock that moved with T ran on
  REQUIRE(x3d_session_remove_route(s, clock, "isActive", made[0], "visible") == X3D_OK);

  // A node with two places needs a name for the one to leave.
  REQUIRE(x3d_session_insert(s, a, "children", 0, t) == X3D_OK);
  edits[0] = make(X3D_SCENE_EDIT_REMOVE, t);
  CHECK(x3d_session_edit(s, edits, 1, &failed) == X3D_ERR_ARGUMENT);
  CHECK(failed == 0);
  edits[0].has_from = 1;
  edits[0].from_parent = a;
  edits[0].from_index = SIZE_MAX;
  REQUIRE(x3d_session_edit(s, edits, 1, nullptr) == X3D_OK);
  CHECK(below(a) == 0);
  CHECK(below(b) == 2);
  CHECK(x3d_session_edit(s, edits, 1, &failed) == X3D_ERR_NOT_FOUND); // no longer there

  edits[0].kind = x3d_scene_edit_kind(99);
  CHECK(x3d_session_edit(s, edits, 1, &failed) == X3D_ERR_ARGUMENT);
  edits[0] = make(X3D_SCENE_EDIT_REMOVE, nullptr);
  CHECK(x3d_session_edit(s, edits, 1, &failed) == X3D_ERR_ARGUMENT);
  edits[0] = make(X3D_SCENE_EDIT_ADD_ROUTE, clock);
  edits[0].to = view;
  CHECK(x3d_session_edit(s, edits, 1, &failed) == X3D_ERR_ARGUMENT); // no field names
  CHECK(x3d_session_edit(s, nullptr, 1, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_edit(s, nullptr, 0, nullptr) == X3D_OK);
  CHECK(x3d_session_tick(s, 2) == X3D_OK);
  CHECK(x3d_session_destroy(s) == X3D_OK);
}

TEST_CASE("C API writes the running scene as text") {
  x3d_session *session = start(R"(<X3D profile="Full" version="4.1"><Scene>
    <ProtoDeclare name="Lit"><ProtoInterface><field name="on" type="SFBool" accessType="inputOutput" value="true"/></ProtoInterface>
      <ProtoBody><PointLight><IS><connect nodeField="on" protoField="on"/></IS></PointLight></ProtoBody></ProtoDeclare>
    <Group DEF="G"/><TimeSensor DEF="Clock"/><ProtoInstance name="Lit" DEF="L"/></Scene></X3D>)");
  const x3d_node *group = nullptr, *clock = nullptr, *instance = nullptr, *made = nullptr;
  REQUIRE(x3d_session_find_def(session, "G", &group) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Clock", &clock) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "L", &instance) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_session_create_nodes(session, "<Transform DEF='G' translation='1 2 3'/>", &made, 1, &count) == X3D_OK);
  REQUIRE(x3d_session_insert(session, group, "children", 0, made) == X3D_OK);
  REQUIRE(x3d_session_add_route(session, clock, "isActive", made, "visible") == X3D_OK);
  x3d_value off{};
  off.type = X3D_SFBOOL;
  const uint8_t no = 0;
  off.data = &no;
  off.count = 1;
  REQUIRE(x3d_session_set_field(session, instance, "on", &off) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  const auto write = [&](const x3d_node *node, x3d_encoding encoding, uint64_t most = 0) {
    x3d_buffer out{};
    x3d_diagnostics *omitted = nullptr;
    REQUIRE(x3d_session_write(session, node, encoding, most, &out, &omitted) == X3D_OK);
    size_t left = 1;
    CHECK(x3d_diagnostics_count(omitted, &left) == X3D_OK);
    CHECK(left == 0);
    x3d_diagnostics_free(omitted);
    std::string text(reinterpret_cast<const char *>(out.data), out.size);
    x3d_buffer_free(&out);
    return text;
  };
  const std::string text = write(nullptr, X3D_ENCODING_XML);
  for (const char *part : {"translation=\"1 2 3\"", "DEF=\"G_2\"", "toNode=\"G_2\"", "value=\"false\""})
    CHECK_MESSAGE(text.find(part) != std::string::npos, part << " in " << text);

  // It loads, and writes itself again.
  x3d_session *again = start(text.c_str());
  REQUIRE(x3d_session_tick(again, 0) == X3D_OK);
  x3d_buffer second{};
  REQUIRE(x3d_session_write(again, nullptr, X3D_ENCODING_XML, 0, &second, nullptr) == X3D_OK);
  CHECK(std::string(reinterpret_cast<const char *>(second.data), second.size) == text);
  x3d_buffer_free(&second);
  CHECK(x3d_session_destroy(again) == X3D_OK);

  CHECK(write(nullptr, X3D_ENCODING_CLASSIC).rfind("#X3D", 0) == 0);
  CHECK(write(nullptr, X3D_ENCODING_JSON).rfind("{", 0) == 0);
  const std::string part = write(made, X3D_ENCODING_XML);
  CHECK(part.find("Transform") != std::string::npos);
  CHECK(part.find("TimeSensor") == std::string::npos);
  CHECK(write(nullptr, X3D_ENCODING_XML, text.size()) == text);

  x3d_buffer out{};
  CHECK(x3d_session_write(session, nullptr, X3D_ENCODING_XML, text.size() - 1, &out, nullptr) == X3D_ERR_LIMIT);
  CHECK(x3d_session_write(session, nullptr, X3D_ENCODING_VRML97, 0, &out, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_write(session, nullptr, X3D_ENCODING_AUTO, 0, &out, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_write(session, nullptr, X3D_ENCODING_XML, 0, nullptr, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_write(nullptr, nullptr, X3D_ENCODING_XML, 0, &out, nullptr) == X3D_ERR_ARGUMENT);
  CHECK(out.data == nullptr);
  CHECK(x3d_session_tick(session, 1) == X3D_OK); // a refusal leaves the session as it was
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API reads and writes SFImage and MFImage values") {
  x3d_session *session = start(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><PixelTexture DEF="Pixels" image="2 1 3 0xFF0000 0x00FF00"/></Appearance><Box/></Shape>
    <Script DEF="S"><field name="frames" type="MFImage" accessType="inputOutput" value="1 1 1 0x80"/></Script>
    </Scene></X3D>)");
  const x3d_node *pixels = nullptr, *script = nullptr;
  REQUIRE(x3d_session_find_def(session, "Pixels", &pixels) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "S", &script) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, pixels, "image", &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  REQUIRE(view.type == X3D_SFIMAGE);
  REQUIRE(view.count == 1);
  const auto *image = static_cast<const x3d_image *>(view.data);
  CHECK(image->width == 2);
  CHECK(image->height == 1);
  CHECK(image->components == 3);
  CHECK(std::vector<uint8_t>(image->pixels, image->pixels + 6) == std::vector<uint8_t>{255, 0, 0, 0, 255, 0});
  x3d_field_value_free(value);

  const uint8_t rgba[] = {1, 2, 3, 4, 5, 6, 7, 8};
  x3d_image next{1, 2, 4, rgba};
  const x3d_value write{X3D_SFIMAGE, 1, &next};
  REQUIRE(x3d_session_set_field(session, pixels, "image", &write) == X3D_OK);
  x3d_image bad{2, 2, 5, rgba};
  const x3d_value invalid{X3D_SFIMAGE, 1, &bad};
  CHECK(x3d_session_set_field(session, pixels, "image", &invalid) == X3D_ERR_ARGUMENT);
  x3d_image overflow{INT32_MAX, INT32_MAX, 4, rgba};
  const x3d_value huge{X3D_SFIMAGE, 1, &overflow};
  CHECK(x3d_session_set_field(session, pixels, "image", &huge) == X3D_ERR_LIMIT);
  const x3d_value wrong{X3D_MFIMAGE, 1, &next};
  CHECK(x3d_session_set_field(session, pixels, "image", &wrong) == X3D_ERR_TYPE);
  CHECK(std::string(x3d_last_error()).starts_with("image is SFImage, and the value is "));
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  REQUIRE(x3d_session_get_field(session, pixels, "image", &value) == X3D_OK);
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  image = static_cast<const x3d_image *>(view.data);
  CHECK(image->height == 2);
  CHECK(image->components == 4);
  CHECK(image->pixels[7] == 8);
  x3d_field_value_free(value);

  REQUIRE(x3d_session_get_field(session, script, "frames", &value) == X3D_OK);
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  CHECK(view.type == X3D_MFIMAGE);
  CHECK(view.count == 1);
  x3d_field_value_free(value);
  const x3d_image two[] = {{1, 1, 1, rgba}, {0, 0, 0, nullptr}};
  const x3d_value list{X3D_MFIMAGE, 2, two};
  REQUIRE(x3d_session_set_field(session, script, "frames", &list) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  REQUIRE(x3d_session_get_field(session, script, "frames", &value) == X3D_OK);
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  CHECK(view.count == 2);
  x3d_field_value_free(value);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API live edits refuse fields they may not change and text beyond the profile") {
  const std::string xml = "<X3D profile='Interchange' version='4.0'><Scene><Transform DEF='T'/>"
                          "<Shape DEF='S'><Box/></Shape></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session *s = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &s) == X3D_OK);
  const x3d_node *t = nullptr, *shape = nullptr, *made = nullptr;
  REQUIRE(x3d_session_find_def(s, "T", &t) == X3D_OK);
  REQUIRE(x3d_session_find_def(s, "S", &shape) == X3D_OK);
  size_t count = 0;
  CHECK(x3d_session_insert(s, t, "addChildren", SIZE_MAX, shape) == X3D_ERR_NOT_WRITABLE);
  CHECK(x3d_session_insert(s, t, "translation", SIZE_MAX, shape) == X3D_ERR_TYPE);
  CHECK(x3d_session_insert(s, t, "nope", SIZE_MAX, shape) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_child_count(s, t, "translation", &count) == X3D_ERR_TYPE);
  CHECK(x3d_session_child_at(s, t, "nope", 0, &made) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_child_at(s, t, "children", 0, &made) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_add_route(s, t, nullptr, t, "translation") == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_remove_route(s, t, "translation", t, nullptr) == X3D_ERR_ARGUMENT);
  // GeoLocation needs the Geospatial component, which Interchange does not have.
  CHECK(x3d_session_create_nodes(s, "<GeoLocation/>", &made, 1, &count) == X3D_ERR_PARSE);
  CHECK(count == 0);
  CHECK(x3d_session_create_nodes(s, "<Group/><Group/>", &made, 1, &count) == X3D_ERR_LIMIT);
  // Every refusal left the session running and its scene as it was.
  REQUIRE(x3d_session_child_count(s, nullptr, nullptr, &count) == X3D_OK);
  CHECK(count == 2);
  CHECK(x3d_session_tick(s, 0) == X3D_OK);
  CHECK(x3d_session_destroy(s) == X3D_OK);
}

TEST_SUITE_END();
