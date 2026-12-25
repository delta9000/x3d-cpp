// Host-fetched resources through x3d_resource_handler: a pending Inline loads
// on the tick its bytes arrive, a pending EXTERNPROTO makes the load pending,
// and a pending Script entry runs once it arrives.
#include "doctest/doctest.h"
#include "c_api_test_calls.hpp"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

using namespace c_api_test;

namespace {

struct Host {
  std::map<std::string, std::string> delivered;
  std::map<std::string, int> asked;
  std::map<std::string, x3d_resource_kind> kinds;
};

x3d_resource_status fetch(void *user, const char *url, x3d_resource_kind kind,
                          x3d_resource_reply *reply) {
  auto &host = *static_cast<Host *>(user);
  CHECK((kind == X3D_RESOURCE_KIND_INLINE || kind == X3D_RESOURCE_KIND_EXTERNPROTO ||
         kind == X3D_RESOURCE_KIND_SCRIPT || kind == X3D_RESOURCE_KIND_METADATA));
  host.kinds[url] = kind;
  ++host.asked[url];
  const auto it = host.delivered.find(url);
  if (it == host.delivered.end()) return X3D_RESOURCE_STATUS_PENDING;
  return x3d_test_reply(reply, it->second.data(), it->second.size());
}

size_t itemCount(x3d_session *session) {
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes, sizeof changes) == X3D_OK);
  const size_t n = changes.added.count;
  x3d_delta_free(delta);
  return n;
}

std::string text(x3d_string s) { return std::string(s.data, s.size); }

} // namespace

TEST_CASE("C API: an embedded NUL skips the URL without fetching its prefix") {
  Host host;
  host.delivered["https://example.test/safe.x3d"] =
      "<X3D><Scene><Shape><Box/></Shape></Scene></X3D>";
  const std::string json = R"({"X3D":{"@profile":"Full","@version":"4.0","Scene":{
    "-children":[{"Inline":{"@url":["bad.x3d\u0000suffix","safe.x3d"]}}]}}})";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(json.data(), json.size(), X3D_ENCODING_JSON,
                                             "https://example.test", fetch, &host, &doc) == X3D_OK);
  x3d_doc_free(doc);
  CHECK(host.asked.count("https://example.test/bad.x3d") == 0);
  CHECK(host.asked.count("https://example.test/safe.x3d") == 1);
}

TEST_CASE("C API: node paths name and find a node inside a loaded Inline") {
  Host host;
  host.delivered["https://example.test/rig.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Transform DEF='Head'>"
      "<Shape><Box/></Shape></Transform></Scene></X3D>";
  const std::string xml = "<X3D profile='Full' version='4.0'><Scene>"
                          "<Inline DEF='Rig' url='\"rig.x3d\"'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                                             "https://example.test", fetch, &host, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  const x3d_node *head = nullptr;
  REQUIRE(x3d_session_find_path(session, "Rig::Head", &head) == X3D_OK);
  x3d_buffer path{};
  REQUIRE(x3d_session_node_path(session, head, &path) == X3D_OK);
  CHECK(textOf(path) == "Rig::Head");
  x3d_buffer_free(&path);
  const x3d_node *missing = head;
  CHECK(x3d_session_find_path(session, "Rig::Tail", &missing) == X3D_ERR_NOT_FOUND);
  CHECK(missing == nullptr);
  CHECK(x3d_session_find_path(session, "Nobody::Head", &missing) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: Inline load failures arrive as typed resource diagnostics") {
  Host host;
  host.delivered["https://example.test/bad.x3d"] = "this is not an X3D document";
  const std::string xml = "<X3D profile='Full' version='4.0'><Scene>\n"
                          "<Inline DEF='Broken' url='\"bad.x3d\"'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                                             "https://example.test", fetch, &host, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  size_t cursor = 0;
  x3d_resource_diagnostics *list = nullptr;
  CHECK(x3d_session_inline_diagnostics(session, nullptr, &list) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_inline_diagnostics(session, &cursor, &list) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_resource_diagnostics_count(list, &count) == X3D_OK);
  REQUIRE(count >= 1);
  CHECK(cursor >= count);
  x3d_resource_diagnostic d{};
  REQUIRE(x3d_resource_diagnostics_at(list, 0, &d, sizeof d) == X3D_OK);
  // No candidate parsed: the whole url list is unresolved.
  CHECK(d.reason == X3D_RESOURCE_REASON_UNRESOLVED);
  CHECK(text(d.node_type) == "Inline");
  CHECK(text(d.node_def) == "Broken");
  CHECK(text(d.field) == "url");
  CHECK(text(d.detail).find("bad.x3d") != std::string::npos);
  CHECK(d.line == 2);
  CHECK(x3d_resource_diagnostics_at(list, count, &d, sizeof d) == X3D_ERR_NOT_FOUND);
  x3d_resource_diagnostics_free(list);

  // The cursor has passed the reports: nothing new on the next read.
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  REQUIRE(x3d_session_inline_diagnostics(session, &cursor, &list) == X3D_OK);
  REQUIRE(x3d_resource_diagnostics_count(list, &count) == X3D_OK);
  CHECK(count == 0);
  x3d_resource_diagnostics_free(list);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: diagnostics give lines of the document's own file only") {
  Host host;
  host.delivered["https://example.test/broken.x3d"] = "<X3D><Scene>\n\n\n\n\n\n<Shape></Scene></X3D>";
  host.delivered["https://example.test/poor.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene>\n\n\n\n\n\n\n<Spher/><Inline url='\"broken.x3d\"'/></Scene></X3D>";
  const std::string xml = "<X3D profile='Full' version='4.0'><Scene>\n<Inline url='\"broken.x3d\"'/>\n"
                          "<Inline url='\"poor.x3d\"'/>\n"
                          "<ExternProtoDeclare name='E' url='\"broken.x3d#E\"'/><ProtoInstance name='E'/>\n"
                          "<Script DEF='S'>\n<![CDATA[ecmascript:\nfunction f( {]]></Script></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, "https://example.test", fetch, &host,
                        &doc) == X3D_OK);
  CHECK(x3d_last_error_line() == 0);
  x3d_diagnostics *list = nullptr;
  REQUIRE(x3d_doc_validate(doc, &list) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(list, &count) == X3D_OK);
  bool inlined = false, script = false;
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic d{};
    REQUIRE(x3d_diagnostics_at(list, i, &d, sizeof d) == X3D_OK);
    CAPTURE(d.message);
    CHECK(d.line <= 5);
    inlined |= d.category == X3D_DIAGNOSTIC_CATEGORY_INLINE && d.line == 2;
    if (d.category == X3D_DIAGNOSTIC_CATEGORY_SCRIPT) {
      script = true;
      CHECK(d.line == 5);
    }
  }
  CHECK(inlined);
  CHECK(script == ((x3d_test_build().features & X3D_FEATURE_SCRIPT_ENGINE) != 0));
  // A host built before the line writes its own shorter struct.
  struct { x3d_diagnostic_category category; x3d_diagnostic_severity severity; const char *message; } old{};
  CHECK(x3d_diagnostics_at(list, 0, reinterpret_cast<x3d_diagnostic *>(&old), sizeof old) == X3D_OK);
  CHECK(old.message != nullptr);
  x3d_diagnostics_free(list);
  x3d_doc_free(doc);

  const std::string &broken = host.delivered["https://example.test/broken.x3d"];
  CHECK(x3d_test_load(broken.data(), broken.size(), X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) ==
        X3D_ERR_PARSE);
  CHECK(x3d_last_error_line() == 7);
  CHECK(std::string(x3d_last_error()).find("line 7") != std::string::npos);
  CHECK(x3d_doc_load_memory(nullptr, 0, nullptr, &doc) == X3D_ERR_ARGUMENT);
  CHECK(x3d_last_error_line() == 0);
}

TEST_CASE("C API: a host-fetched Inline loads when its bytes arrive") {
  Host host;
  const std::string xml = "<X3D profile='Full' version='4.0'><Scene>"
                          "<Viewpoint description='Start'/>"
                          "<Inline url='\"child.x3d\"'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                                             "https://example.test/worlds", fetch, &host,
                                             &doc) == X3D_OK);
  // Pending is not a failure.
  x3d_diagnostics *diagnostics = nullptr;
  REQUIRE(x3d_doc_validate(doc, &diagnostics) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(diagnostics, &count) == X3D_OK);
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic d{};
    REQUIRE(x3d_diagnostics_at(diagnostics, i, &d, sizeof d) == X3D_OK);
    CHECK(d.category != X3D_DIAGNOSTIC_CATEGORY_INLINE);
  }
  x3d_diagnostics_free(diagnostics);

  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(itemCount(session) == 0);
  CHECK(host.asked["https://example.test/worlds/child.x3d"] >= 2);

  host.delivered["https://example.test/worlds/child.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape>"
      "<ViewpointGroup description='Tour'><Viewpoint description='Inside'/></ViewpointGroup>"
      "</Scene></X3D>";
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  CHECK(itemCount(session) == 1);

  size_t viewpointCount = 0;
  REQUIRE(x3d_session_viewpoint_count(session, &viewpointCount) == X3D_OK);
  REQUIRE(viewpointCount == 2);
  x3d_viewpoint_data viewpoint{};
  REQUIRE(x3d_session_viewpoint_at(session, 1, &viewpoint, sizeof viewpoint) == X3D_OK);
  CHECK(std::string(viewpoint.description) == "Inside");
  CHECK(viewpoint.bound == 0);
  x3d_viewpoint_group_data group{};
  REQUIRE(x3d_session_viewpoint_group_at(session, 1, 0, &group, sizeof group) == X3D_OK);
  CHECK(std::string(group.description) == "Tour");
  REQUIRE(x3d_session_bind_viewpoint(session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK);
  REQUIRE(x3d_session_viewpoint_at(session, 1, &viewpoint, sizeof viewpoint) == X3D_OK);
  CHECK(viewpoint.bound == 1);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a loaded Inline handle survives URL replacement and unload") {
  Host host;
  host.delivered["memory://world/one.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  host.delivered["memory://world/two.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape><Shape><Sphere/></Shape></Scene></X3D>";
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Group><Inline DEF='Asset' url='"one.x3d"'/></Group>
    <Transform translation='5 0 0'><Inline USE='Asset'/></Transform></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
              "memory://world", fetch, &host, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  const x3d_node *asset = nullptr;
  REQUIRE(x3d_session_find_def(session, "Asset", &asset) == X3D_OK);
  auto check = [&](double time, size_t items) {
    REQUIRE(x3d_session_tick(session, time) == X3D_OK);
    const x3d_node *current = nullptr;
    REQUIRE(x3d_session_find_def(session, "Asset", &current) == X3D_OK);
    CHECK(current == asset);
    x3d_string type{};
    REQUIRE(x3d_session_node_type(session, asset, &type) == X3D_OK);
    CHECK(std::string(type.data, type.size) == "Inline");
    CHECK(itemCount(session) == items);
  };
  check(0, 2);
  const x3d_string url{"two.x3d", 7};
  const x3d_value replacement{X3D_MFSTRING, 1, &url};
  REQUIRE(x3d_session_set_field(session, asset, "url", &replacement) == X3D_OK);
  check(1, 4);
  uint8_t enabled = 0;
  const x3d_value load{X3D_SFBOOL, 1, &enabled};
  REQUIRE(x3d_session_set_field(session, asset, "load", &load) == X3D_OK);
  check(2, 0);
  enabled = 1;
  REQUIRE(x3d_session_set_field(session, asset, "load", &load) == X3D_OK);
  check(3, 4);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C pick: a shared Inline keeps both placements and its own PROTO scope") {
  Host host;
  host.delivered["memory://world/part.x3d"] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Group/>
    <ProtoDeclare name='Part'><ProtoBody><Group>
      <Shape DEF='Surface'><Sphere DEF='Solid'/></Shape>
    </Group></ProtoBody></ProtoDeclare>
    <ProtoInstance name='Part' DEF='Inside'/>
  </Scene></X3D>)";
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform DEF='Front'><Inline DEF='Mount' url='"part.x3d"'/></Transform>
    <Transform DEF='Back' translation='0 0 -4'><Inline USE='Mount'/></Transform>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
              "memory://world", fetch, &host, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  const x3d_ray ray{{0, 0, 5}, {0, 0, -1}};
  x3d_pick_hit hits[2]{};
  size_t count = 0;
  REQUIRE(pick(session, &ray, hits, 2, &count) == X3D_OK);
  REQUIRE(count == 2);
  CHECK(hits[0].item_id == UINT32_MAX);
  const auto *shape = hits[0].shape;
  REQUIRE(itemCount(session) == 2);
  REQUIRE(pick(session, &ray, hits, 2, &count) == X3D_OK);
  REQUIRE(count == 2);
  CHECK(hits[0].item_id != hits[1].item_id);
  CHECK(hits[0].geometry == hits[1].geometry);
  const x3d_node *mount = nullptr;
  REQUIRE(x3d_session_find_def(session, "Mount", &mount) == X3D_OK);
  for (size_t i = 0; i < count; ++i) {
    const auto &hit = hits[i];
    float world[16]{};
    REQUIRE(x3d_session_item_transform(session, hit.item_id, world) == X3D_OK);
    CHECK(world[14] == (i ? -4 : 0));
    REQUIRE(hit.path_count == 4);
    const x3d_node *root = nullptr;
    REQUIRE(x3d_session_find_def(session, i ? "Back" : "Front", &root) == X3D_OK);
    CHECK(hit.path[0].node == root);
    CHECK(hit.path[1].node == mount);
    CHECK(hit.path[1].enters_inline == 1);
    CHECK(hit.path[2].field.size == 0);
    CHECK(hit.path[2].index == 1);
    CHECK(std::string(hit.path[2].proto_name.data, hit.path[2].proto_name.size) == "Part");
    CHECK(std::string(hit.path[3].def.data, hit.path[3].def.size) == "Surface");
    CHECK(hit.path[3].node == shape);
    CHECK(hit.shape == shape);
    x3d_string type{};
    REQUIRE(x3d_session_node_type(session, hit.path[3].node, &type) == X3D_OK);
    CHECK(std::string(type.data, type.size) == "Shape");
    REQUIRE(x3d_session_node_type(session, hit.geometry, &type) == X3D_OK);
    CHECK(std::string(type.data, type.size) == "Sphere");
  }
  const x3d_node *outside = nullptr;
  CHECK(x3d_session_find_def(session, "Inside", &outside) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_find_def(session, "Surface", &outside) == X3D_ERR_NOT_FOUND);
  const uint8_t off = 0;
  const x3d_value load{X3D_SFBOOL, 1, &off};
  REQUIRE(x3d_session_set_field(session, mount, "load", &load) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  x3d_string type{};
  CHECK(x3d_session_node_type(session, shape, &type) == X3D_ERR_DETACHED);
  REQUIRE(pick(session, &ray, nullptr, 0, &count) == X3D_OK);
  CHECK(count == 0);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a host-fetched Inline may name a glTF model") {
  Host host;
  const std::string xml = "<X3D profile='Full' version='4.0'><Scene>"
                          "<Inline url='\"twobox.glb\"'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                                             "https://example.test/models", fetch, &host,
                                             &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(itemCount(session) == 0);
  std::ifstream glb(X3D_C_TEST_GLB, std::ios::binary);
  host.delivered["https://example.test/models/twobox.glb"] =
      std::string(std::istreambuf_iterator<char>(glb), {});
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  CHECK(host.kinds.at("https://example.test/models/twobox.glb") == X3D_RESOURCE_KIND_INLINE);
  CHECK(itemCount(session) == 2);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a watched GeoMetadata link uses the metadata resource kind") {
  Host host;
  const std::string url = "memory://terrain/survey.xml";
  const std::string xml = R"(<X3D version="4.0" profile="Full"><Scene>
    <LoadSensor DEF="Watch"><GeoMetadata containerField="children" url='"survey.xml"'/></LoadSensor>
    </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                              "memory://terrain", nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(host.kinds.at(url) == X3D_RESOURCE_KIND_METADATA);
  host.delivered[url] = "<survey/>";
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  const x3d_node *sensor = nullptr;
  REQUIRE(x3d_session_find_def(session, "Watch", &sensor) == X3D_OK);
  x3d_field_value *field = nullptr;
  REQUIRE(x3d_session_get_field(session, sensor, "isLoaded", &field) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(field, &view) == X3D_OK);
  CHECK(*static_cast<const uint8_t *>(view.data) != 0);
  x3d_field_value_free(field);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: EXTERNPROTO interface mismatches are validation errors") {
  Host host;
  host.delivered["memory://world/item.x3d"] = R"(<X3D profile='Interchange' version='4.0'>
    <Scene><ProtoDeclare name='Item'><ProtoInterface>
      <field name='value' type='SFFloat' accessType='inputOutput' value='1'/>
    </ProtoInterface><ProtoBody><Transform/></ProtoBody></ProtoDeclare></Scene></X3D>)";
  const std::string source = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='External' url='"item.x3d#Item"'>
        <field name='value' type='SFString' accessType='inputOutput'/>
        <field name='missing' type='SFFloat' accessType='inputOutput'/>
      </ExternProtoDeclare>
      <ProtoInstance name='External'/>
    </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(source.data(), source.size(), X3D_ENCODING_XML,
              "memory://world", fetch, &host, &doc) == X3D_OK);
  x3d_diagnostics *diagnostics = nullptr;
  REQUIRE(x3d_doc_validate(doc, &diagnostics) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(diagnostics, &count) == X3D_OK);
  std::vector<std::string> errors;
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic entry{};
    REQUIRE(x3d_diagnostics_at(diagnostics, i, &entry, sizeof entry) == X3D_OK);
    if (entry.category == X3D_DIAGNOSTIC_CATEGORY_PROTO && entry.severity == X3D_DIAGNOSTIC_SEVERITY_ERROR)
      errors.emplace_back(entry.message);
  }
  x3d_diagnostics_free(diagnostics);
  x3d_doc_free(doc);
  REQUIRE(errors.size() == 2);
  CHECK(errors[0].find("has type SFString, but implementation declares SFFloat") != std::string::npos);
  CHECK(errors[1].find("'missing' is missing from the implementation") != std::string::npos);
}

TEST_CASE("C API: incompatible EXTERNPROTO produces a profile error and loads the fallback") {
  Host host;
  host.delivered["memory://world/high.x3d"] = R"(
    <X3D profile='Interchange' version='4.0'>
      <head><component name='Scripting' level='1'/></head>
      <Scene><ProtoDeclare name='Item'><ProtoBody><WorldInfo/></ProtoBody></ProtoDeclare></Scene>
    </X3D>)";
  host.delivered["memory://world/fit.x3d"] = R"(
    <X3D profile='Interchange' version='4.0'><Scene>
      <ProtoDeclare name='Item'><ProtoBody><Shape><Box/></Shape></ProtoBody></ProtoDeclare>
    </Scene></X3D>)";
  const std::string source = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
      <ExternProtoDeclare name='External' url='"high.x3d#Item" "fit.x3d#Item"'/>
      <ProtoInstance name='External'/>
    </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(source.data(), source.size(), X3D_ENCODING_XML,
              "memory://world", fetch, &host, &doc) == X3D_OK);
  CHECK(host.asked["memory://world/high.x3d"] == 1);
  CHECK(host.asked["memory://world/fit.x3d"] == 1);
  x3d_diagnostics *diagnostics = nullptr;
  REQUIRE(x3d_doc_validate(doc, &diagnostics) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(diagnostics, &count) == X3D_OK);
  unsigned capabilityErrors = 0;
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic entry{};
    REQUIRE(x3d_diagnostics_at(diagnostics, i, &entry, sizeof entry) == X3D_OK);
    if (entry.category == X3D_DIAGNOSTIC_CATEGORY_PROFILE && entry.severity == X3D_DIAGNOSTIC_SEVERITY_ERROR &&
        std::string_view(entry.message).find("Scripting:1") != std::string_view::npos)
      ++capabilityErrors;
  }
  CHECK(capabilityErrors == 1);
  x3d_diagnostics_free(diagnostics);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  CHECK(itemCount(session) == 1);
  REQUIRE(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a pending EXTERNPROTO returns X3D_PENDING until its bytes arrive") {
  Host host;
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<ExternProtoDeclare name='Ball' url='\"ball.x3d#Ball\"'/>"
      "<ProtoInstance name='Ball'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  CHECK(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                                           "https://example.test/worlds", fetch, &host,
                                           &doc) == X3D_PENDING);
  CHECK(doc == nullptr);
  CHECK(std::strstr(x3d_last_error(), "https://example.test/worlds/ball.x3d") != nullptr);

  host.delivered["https://example.test/worlds/ball.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><ProtoDeclare name='Ball'><ProtoBody>"
      "<Shape><Sphere/></Shape></ProtoBody></ProtoDeclare></Scene></X3D>";
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                                             "https://example.test/worlds", fetch, &host,
                                             &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(itemCount(session) == 1);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

namespace {
float translationX(x3d_session *session, const char *def) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, node, "translation", &value) ==
          X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  const float x = static_cast<const float *>(view.data)[0];
  x3d_field_value_free(value);
  return x;
}
} // namespace

TEST_CASE("C API: deferred EXTERNPROTO keeps its handle and emits only later events") {
  Host host;
  const std::string xml = R"(<X3D profile='Interchange' version='4.0'>
    <head><component name='Networking' level='3'/></head><Scene>
    <ExternProtoDeclare name='External' url='"item.x3d#Item"'>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
      <field name='gain' type='SFFloat' accessType='inputOutput'/>
      <field name='position' type='SFVec3f' accessType='inputOutput'/>
    </ExternProtoDeclare>
    <ProtoInstance name='External' DEF='Waiting'>
      <fieldValue name='position' value='7 8 9'/>
    </ProtoInstance>
    <Transform DEF='Sink'/>
    <ROUTE fromNode='Waiting' fromField='reported' toNode='Sink' toField='set_translation'/>
  </Scene></X3D>)";
  x3d_load_options options{};
  options.struct_size = offsetof(x3d_load_options, defer_extern_protos);
  options.encoding = X3D_ENCODING_XML;
  options.base_dir = "memory://project";
  options.resource_handler = fetch;
  options.resource_user = &host;
  options.defer_extern_protos = 1;
  x3d_doc *doc = nullptr;
  CHECK(x3d_test_load_with(xml.data(), xml.size(), &options, &doc) == X3D_PENDING);
  CHECK(doc == nullptr);
  host.asked.clear();
  options.struct_size = sizeof options;
  REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &options, &doc) == X3D_OK);
  const std::string url = "memory://project/item.x3d";
  CHECK(host.asked[url] == 1);

  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *waiting = nullptr;
  REQUIRE(x3d_session_find_def(session, "Waiting", &waiting) == X3D_OK);
  const auto fieldX = [&](const char *field, x3d_field_type type) {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, waiting, field, &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    REQUIRE(view.type == type);
    const auto x = static_cast<const float *>(view.data)[0];
    x3d_field_value_free(value);
    return x;
  };
  struct Observer {
    const x3d_node *node;
    std::vector<float> values;
  } observed{waiting, {}};
  x3d_listener_id listener = 0;
  REQUIRE(x3d_session_add_field_listener(session, waiting, "reported",
      [](void *user, const x3d_node *node, const char *field, const x3d_value *value) {
        auto &observer = *static_cast<Observer *>(user);
        CHECK(node == observer.node);
        CHECK(std::string_view(field) == "reported");
        REQUIRE(value->type == X3D_SFVEC3F);
        observer.values.push_back(static_cast<const float *>(value->data)[0]);
      }, &observed, &listener) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(host.asked[url] == 2);
  CHECK(fieldX("reported", X3D_SFVEC3F) == 0);
  CHECK(fieldX("gain", X3D_SFFLOAT) == 0);
  CHECK(fieldX("position", X3D_SFVEC3F) == 7);
  CHECK(itemCount(session) == 0);
  CHECK(observed.values.empty());
  host.delivered[url] = R"(<X3D profile='Interchange' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoInterface>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
      <field name='gain' type='SFFloat' accessType='inputOutput' value='2'/>
      <field name='position' type='SFVec3f' accessType='inputOutput' value='1 2 3'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='scale_changed' protoField='reported'/>
        <connect nodeField='translation' protoField='position'/></IS><Shape><Box/></Shape>
    </Transform></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(host.asked[url] == 3);
  const x3d_node *active = nullptr;
  REQUIRE(x3d_session_find_def(session, "Waiting", &active) == X3D_OK);
  CHECK(active == waiting);
  CHECK(fieldX("reported", X3D_SFVEC3F) == 1);
  CHECK(fieldX("gain", X3D_SFFLOAT) == 2);
  CHECK(fieldX("position", X3D_SFVEC3F) == 7);
  CHECK(itemCount(session) == 1);
  CHECK(observed.values.empty());
  CHECK(translationX(session, "Sink") == 0);

  const float changed[] = {4, 5, 6};
  const x3d_value scale{X3D_SFVEC3F, 1, changed};
  REQUIRE(x3d_session_post_event(session, waiting, "scale", &scale) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  CHECK(observed.values == std::vector<float>{4});
  CHECK(translationX(session, "Sink") == 4);
  CHECK(host.asked[url] == 3);
  CHECK(x3d_session_remove_field_listener(session, listener) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a prototype field can share a name with a different body field") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='ColorRelay'><ProtoInterface>
      <field name='translation' type='SFColor' accessType='inputOutput' value='0 1 0'/>
    </ProtoInterface><ProtoBody><Transform translation='1 2 3'/></ProtoBody></ProtoDeclare>
    <ProtoInstance name='ColorRelay' DEF='Relay'/>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *relay = nullptr;
  REQUIRE(x3d_session_find_def(session, "Relay", &relay) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_session_field_count(session, relay, &count) == X3D_OK);
  REQUIRE(count == 2);
  x3d_field_desc desc{};
  REQUIRE(x3d_session_field_at(session, relay, 1, &desc, sizeof desc) == X3D_OK);
  CHECK(std::string(desc.name) == "translation");
  CHECK(desc.type == X3D_SFCOLOR);
  const auto readColor = [&] {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, relay, "translation", &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFCOLOR);
    const auto *rgb = static_cast<const float *>(view.data);
    const std::vector<float> result(rgb, rgb + 3);
    x3d_field_value_free(value);
    return result;
  };
  CHECK(readColor() == std::vector<float>{0, 1, 0});
  const float red[] = {1, 0, 0};
  const x3d_value color{X3D_SFCOLOR, 1, red};
  REQUIRE(x3d_session_post_event(session, relay, "set_translation", &color) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(readColor() == std::vector<float>{1, 0, 0});
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a PROTO output reads the connected body's initial value") {
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Local'><ProtoInterface>
      <field name='reported' type='SFVec3f' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody><Transform>
      <IS><connect nodeField='scale_changed' protoField='reported'/></IS>
    </Transform></ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='Source' name='Local'/>
    <Transform DEF='Sink'/>
    <ROUTE fromNode='Source' fromField='reported' toNode='Sink' toField='set_translation'/>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *source = nullptr;
  REQUIRE(x3d_session_find_def(session, "Source", &source) == X3D_OK);
  const auto readOutputX = [&] {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, source, "reported", &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFVEC3F);
    const auto x = static_cast<const float *>(view.data)[0];
    x3d_field_value_free(value);
    return x;
  };
  CHECK(readOutputX() == 1);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(translationX(session, "Sink") == 0);
  const float changed[] = {7, 8, 9};
  const x3d_value scale{X3D_SFVEC3F, 1, changed};
  REQUIRE(x3d_session_post_event(session, source, "scale", &scale) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(readOutputX() == 7);
  CHECK(translationX(session, "Sink") == 7);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a PROTO output follows the latest of multiple IS sources") {
  const std::string open = "<X3D profile='Full' version='4.0'><Scene>";
  const std::string close = "</Scene></X3D>";
  const std::string implementation = R"(
    <ProtoDeclare name='Combined'><ProtoInterface>
      <field name='firstFraction' type='SFFloat' accessType='inputOnly'/>
      <field name='secondFraction' type='SFFloat' accessType='inputOnly'/>
      <field name='reported' type='SFFloat' accessType='outputOnly'/>
    </ProtoInterface><ProtoBody>
      <Group/>
      <ScalarInterpolator key='0 1' keyValue='0.125 0.375'><IS>
        <connect nodeField='set_fraction' protoField='firstFraction'/>
        <connect nodeField='value_changed' protoField='reported'/>
      </IS></ScalarInterpolator>
      <ScalarInterpolator key='0 1' keyValue='0.5 1'><IS>
        <connect nodeField='set_fraction' protoField='secondFraction'/>
        <connect nodeField='value_changed' protoField='reported'/>
      </IS></ScalarInterpolator>
    </ProtoBody></ProtoDeclare>)";
  const std::string instances = R"(
    <ProtoInstance DEF='Source' name='Combined'/>
    <Shape><Appearance><Material DEF='Sink'/></Appearance><Box/></Shape>
    <ROUTE fromNode='Source' fromField='reported' toNode='Sink' toField='set_shininess'/>
  )";
  bool deferred = false;
  SUBCASE("declared in the scene") {}
  SUBCASE("attached after the listener is registered") { deferred = true; }
  const std::string external = R"(<ExternProtoDeclare name='Combined' url='"item.x3d#Combined"'>
    <field name='firstFraction' type='SFFloat' accessType='inputOnly'/>
    <field name='secondFraction' type='SFFloat' accessType='inputOnly'/>
    <field name='reported' type='SFFloat' accessType='outputOnly'/>
  </ExternProtoDeclare>)";
  const std::string xml = open + (deferred ? external : implementation) + instances + close;
  Host host;
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.encoding = X3D_ENCODING_XML;
  options.base_dir = "memory://project";
  options.resource_handler = fetch;
  options.resource_user = &host;
  options.defer_extern_protos = 1;
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load_with(xml.data(), xml.size(), &options, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *source = nullptr;
  const x3d_node *sink = nullptr;
  REQUIRE(x3d_session_find_def(session, "Source", &source) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Sink", &sink) == X3D_OK);
  const auto readFloat = [&](const x3d_node *node, const char *field) {
    x3d_field_value *value = nullptr;
    REQUIRE(x3d_session_get_field(session, node, field, &value) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFFLOAT);
    const auto result = *static_cast<const float *>(view.data);
    x3d_field_value_free(value);
    return result;
  };
  std::vector<float> observed;
  x3d_listener_id listener = 0;
  REQUIRE(x3d_session_add_field_listener(session, source, "reported",
      [](void *user, const x3d_node *, const char *field, const x3d_value *value) {
        CHECK(std::string_view(field) == "reported");
        REQUIRE(value->type == X3D_SFFLOAT);
        static_cast<std::vector<float> *>(user)->push_back(*static_cast<const float *>(value->data));
      }, &observed, &listener) == X3D_OK);
  if (deferred) {
    CHECK(readFloat(source, "reported") == 0);
    host.delivered["memory://project/item.x3d"] = open + implementation + close;
    REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
    CHECK(observed.empty());
  }
  const auto drive = [&](const char *field, float fraction, double time) {
    const x3d_value input{X3D_SFFLOAT, 1, &fraction};
    REQUIRE(x3d_session_post_event(session, source, field, &input) == X3D_OK);
    REQUIRE(x3d_session_tick(session, time) == X3D_OK);
  };
  drive("firstFraction", 0.5f, 1);
  CHECK(readFloat(source, "reported") == 0.25f);
  CHECK(readFloat(sink, "shininess") == 0.25f);
  drive("secondFraction", 0.5f, 2);
  CHECK(readFloat(source, "reported") == 0.75f);
  CHECK(readFloat(sink, "shininess") == 0.75f);
  drive("firstFraction", 0.75f, 3);
  CHECK(readFloat(source, "reported") == 0.3125f);
  CHECK(readFloat(sink, "shininess") == 0.3125f);
  CHECK(observed == std::vector<float>{0.25f, 0.75f, 0.3125f});
  CHECK(x3d_session_remove_field_listener(session, listener) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: an opted-in Inline displays ready content while its EXTERNPROTO waits") {
  Host host;
  const std::string base = "memory://project";
  const auto childUrl = base + "/sub/child.x3d";
  const auto libraryUrl = base + "/sub/item.x3d";
  host.delivered[childUrl] = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='External' url='"item.x3d#Item"'/>
    <Shape><Box/></Shape><ProtoInstance DEF='Waiting' name='External'/>
    <EXPORT localDEF='Waiting'/>
  </Scene></X3D>)";
  const std::string world = R"(<X3D profile='Full' version='4.0'><Scene>
    <Inline DEF='Child' url='"sub/child.x3d"'/>
    <IMPORT inlineDEF='Child' importedDEF='Waiting' AS='Imported'/>
  </Scene></X3D>)";
  x3d_load_options options{};
  options.struct_size = sizeof options;
  options.encoding = X3D_ENCODING_XML;
  options.base_dir = base.c_str();
  options.resource_handler = fetch;
  options.resource_user = &host;
  options.defer_extern_protos = 1;
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load_with(world.data(), world.size(), &options, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *waiting = nullptr;
  REQUIRE(x3d_session_find_def(session, "Imported", &waiting) == X3D_OK);
  CHECK(itemCount(session) == 1);
  CHECK(host.asked[childUrl] == 1);
  CHECK(host.asked[libraryUrl] == 1);
  host.delivered[libraryUrl] = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Item'><ProtoBody><Shape><Sphere/></Shape></ProtoBody></ProtoDeclare>
  </Scene></X3D>)";
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  const x3d_node *attached = nullptr;
  REQUIRE(x3d_session_find_def(session, "Imported", &attached) == X3D_OK);
  CHECK(attached == waiting);
  CHECK(itemCount(session) == 2);
  CHECK(host.asked[childUrl] == 1);
  CHECK(host.asked[libraryUrl] == 2);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE(
    "C API: scripts run on the linked engine and fetch through the handler") {
  if (!x3d_test_build().script_engine) {
    x3d_doc *doc = nullptr;
    const std::string xml = "<X3D><Scene/></X3D>";
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML,
                                nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.scripts = 1;
    x3d_session *session = nullptr;
    CHECK(x3d_session_create(&doc, &options, &session) ==
          X3D_ERR_UNSUPPORTED);
    x3d_doc_free(doc);
    return;
  }
  Host host;
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Transform DEF='A'/><Transform DEF='B'/>"
      "<Script DEF='Inline'><field name='out' type='SFVec3f' "
      "accessType='outputOnly'/>"
      "<![CDATA[ecmascript: function initialize() { out = new SFVec3f(1, 0, "
      "0); }]]></Script>"
      "<Script DEF='Fetched' url='\"js/mover.js\"'>"
      "<field name='out' type='SFVec3f' accessType='outputOnly'/></Script>"
      "<ROUTE fromNode='Inline' fromField='out' toNode='A' "
      "toField='translation'/>"
      "<ROUTE fromNode='Fetched' fromField='out' toNode='B' "
      "toField='translation'/>"
      "</Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(
              xml.data(), xml.size(), X3D_ENCODING_XML,
              "https://example.test/worlds", fetch, &host, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  options.scripts = 1;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(translationX(session, "A") == 1);
  CHECK(translationX(session, "B") == 0);
  CHECK(host.asked["https://example.test/worlds/js/mover.js"] >= 1);
  host.delivered["https://example.test/worlds/js/mover.js"] =
      "function initialize() { out = new SFVec3f(2, 0, 0); }";
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  CHECK(translationX(session, "B") == 2);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: validate reports Script syntax errors and the session returns Script output") {
  if (!x3d_test_build().script_engine) return;
  const std::string xml =
      "<X3D profile='Immersive' version='4.0'><Scene>"
      "<Script DEF='Broken'><![CDATA[ecmascript: function initialize( { ]]></Script>"
      "<Script DEF='Talker'><field name='ping' type='SFTime' accessType='inputOnly'/>"
      "<![CDATA[ecmascript: function initialize() { Browser.print('hello'); }"
      " function ping(t) { Browser.print('ping'); missing(); }]]></Script>"
      "</Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_diagnostics *diagnostics = nullptr;
  REQUIRE(x3d_doc_validate(doc, &diagnostics) == X3D_OK);
  size_t count = 0, scripts = 0;
  REQUIRE(x3d_diagnostics_count(diagnostics, &count) == X3D_OK);
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic entry{};
    REQUIRE(x3d_diagnostics_at(diagnostics, i, &entry, sizeof entry) == X3D_OK);
    if (entry.category != X3D_DIAGNOSTIC_CATEGORY_SCRIPT) continue;
    ++scripts;
    CHECK(entry.severity == X3D_DIAGNOSTIC_SEVERITY_ERROR);
    CHECK(std::strstr(entry.message, "Script 'Broken'") == entry.message);
  }
  x3d_diagnostics_free(diagnostics);
  CHECK(scripts == 1);

  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = 1;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  auto drain = [&] {
    x3d_buffer log{};
    REQUIRE(x3d_session_script_log(session, &log) == X3D_OK);
    std::string text = textOf(log);
    x3d_buffer_free(&log);
    return text;
  };
  const std::string first = drain();
  CHECK(first.find("Talker: hello\n") != std::string::npos);
  CHECK(first.find("Broken: ") != std::string::npos);
  CHECK(drain().empty());
  const x3d_node *talker = nullptr;
  REQUIRE(x3d_session_find_def(session, "Talker", &talker) == X3D_OK);
  const double at = 0.5;
  const x3d_value time{X3D_SFTIME, 1, &at};
  REQUIRE(x3d_session_post_event(session, talker, "ping", &time) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.5) == X3D_OK);
  const std::string second = drain();
  CHECK(second.find("Talker: ping\n") != std::string::npos);
  CHECK(second.find("missing") != std::string::npos);
  CHECK(second.find("hello") == std::string::npos);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

namespace {
struct WorldRequests {
  std::vector<std::string> loads;
  std::string loadBase;
  bool scriptNamed = false;
  x3d_doc *next = nullptr;
  x3d_status worldStatus = X3D_OK;
};

void onBrowserRequest(void *user, const x3d_browser_request *request) {
  auto &seen = *static_cast<WorldRequests *>(user);
  seen.scriptNamed = request->script != nullptr;
  if (request->kind == X3D_BROWSER_LOAD_URL) {
    CHECK(request->world == nullptr);
    for (size_t i = 0; i < request->url_count; ++i)
      seen.loads.emplace_back(request->urls[i].data, request->urls[i].size);
    seen.loadBase = request->base_url;
  } else {
    REQUIRE(request->kind == X3D_BROWSER_REPLACE_WORLD);
    seen.worldStatus = x3d_world_document(request->world, &seen.next);
  }
}
} // namespace

TEST_CASE("C API: Browser.loadURL and replaceWorld reach the browser handler") {
  if (!x3d_test_build().script_engine) return;
  Host host;
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Transform DEF='A' translation='5 0 0'/>"
      "<Script DEF='S' directOutput='true'><field name='w' type='SFString' "
      "accessType='outputOnly'/>"
      "<![CDATA[ecmascript: function initialize() {"
      " w = Browser.getWorldURL();"
      " Browser.loadURL(new MFString('next.x3d', 'other.x3d'), new MFString());"
      " Browser.replaceWorld(new MFNode(Browser.currentScene.getNamedNode('A'))); }]]>"
      "</Script></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(
              xml.data(), xml.size(), X3D_ENCODING_XML,
              "https://example.test/worlds", fetch, &host, &doc) == X3D_OK);
  WorldRequests seen;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  options.scripts = 1;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  options.browser_handler = onBrowserRequest;
  options.browser_user = &seen;
  options.world_url = "https://example.test/worlds/start.x3d";
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(seen.loads == std::vector<std::string>{"next.x3d", "other.x3d"});
  CHECK(seen.loadBase == "https://example.test/worlds");
  CHECK(seen.scriptNamed);
  REQUIRE(seen.worldStatus == X3D_OK);
  REQUIRE(seen.next != nullptr);

  const x3d_node *script = nullptr;
  REQUIRE(x3d_session_find_def(session, "S", &script) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, script, "w", &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  const auto *url = static_cast<const x3d_string *>(view.data);
  CHECK(std::string(url->data, url->size) == "https://example.test/worlds/start.x3d");
  x3d_field_value_free(value);
  CHECK(x3d_session_destroy(session) == X3D_OK);

  // The copy outlives the session it came from.
  x3d_session *next = nullptr;
  REQUIRE(x3d_session_create(&seen.next, nullptr, &next) == X3D_OK);
  REQUIRE(x3d_session_tick(next, 0) == X3D_OK);
  CHECK(translationX(next, "A") == 5);
  CHECK(x3d_session_destroy(next) == X3D_OK);
}

TEST_CASE("C API: handlers a Script's shutdown() reaches cannot use the session being destroyed") {
  if (!x3d_test_build().script_engine) return;
  struct Closing {
    x3d_session *session = nullptr;
    std::vector<x3d_status> answers;
  } closing;
  const auto handler = [](void *user, const char *, x3d_resource_kind,
                          x3d_resource_reply *) -> x3d_resource_status {
    auto &c = *static_cast<Closing *>(user);
    if (c.session) {
      size_t count = 0;
      c.answers = {x3d_session_destroy(c.session), x3d_session_tick(c.session, 9),
                   x3d_session_child_count(c.session, nullptr, nullptr, &count)};
    }
    return X3D_RESOURCE_STATUS_FAILED;
  };
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene><Script><![CDATA[ecmascript:"
      " function shutdown() { Browser.createX3DFromURL(new MFString('late.x3d')); }]]>"
      "</Script></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) ==
          X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = 1;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  options.resource_handler = handler;
  options.resource_user = &closing;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  closing.session = session;
  CHECK(x3d_session_destroy(session) == X3D_OK);
  CHECK(closing.answers == std::vector<x3d_status>(3, X3D_ERR_BUSY));
}

namespace {

/// What a host callback can call on the session that is running it.
struct Reentry {
  using Call = x3d_status (*)(x3d_session *);
  static constexpr std::pair<const char *, Call> kCalls[] = {
      {"destroy", [](x3d_session *s) { return x3d_session_destroy(s); }},
      {"tick", [](x3d_session *s) { return x3d_session_tick(s, 99); }},
      {"remove", [](x3d_session *s) { return x3d_session_remove(s, nullptr, "", 0); }},
      {"create_nodes",
       [](x3d_session *s) {
         const x3d_node *node = nullptr;
         size_t count = 0;
         return x3d_session_create_nodes(s, "#X3D V4.0 utf8\nPROFILE Full\nShape {}", &node, 1, &count);
       }},
      {"find_def",
       [](x3d_session *s) {
         const x3d_node *node = nullptr;
         return x3d_session_find_def(s, "T", &node);
       }},
      {"snapshot",
       [](x3d_session *s) {
         x3d_delta *delta = nullptr;
         const x3d_status status = x3d_session_snapshot(s, X3D_VIEW_NONE, &delta);
         if (status == X3D_OK) x3d_delta_free(delta);
         return status;
       }},
      {"child_count",
       [](x3d_session *s) {
         size_t count = 0;
         return x3d_session_child_count(s, nullptr, "", &count);
       }},
      {"script_log",
       [](x3d_session *s) {
         x3d_buffer log{};
         const x3d_status status = x3d_session_script_log(s, &log);
         if (status == X3D_OK) x3d_buffer_free(&log);
         return status;
       }},
  };

  x3d_session *session = nullptr;
  std::size_t call = 0;
  bool inside = false;
  // Which callback ran, and what its call answered.
  std::map<std::string, std::set<x3d_status>> answers;

  static void from(void *user, const char *callback) {
    auto &self = *static_cast<Reentry *>(user);
    if (!self.session || self.inside) return;
    self.inside = true;
    self.answers[callback].insert(kCalls[self.call].second(self.session));
    self.inside = false;
  }
};

} // namespace

TEST_CASE("C API: no host callback can end or change the session that runs it") {
  if (!x3d_test_build().script_engine) return;
  const std::string xml = R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform DEF='T'><Shape><Text DEF='X' string='"a"'/></Shape><Inline url='"i.x3d"'/></Transform>
    <TimeSensor DEF='C' loop='true'/>
    <Script DEF='S' directOutput='true'>
      <field name='t' type='SFNode' accessType='initializeOnly'><Transform USE='T'/></field>
      <field name='x' type='SFNode' accessType='initializeOnly'><Text USE='X'/></field>
      <field name='f' type='SFTime' accessType='inputOnly'/><![CDATA[ecmascript:
      function f() {
        Browser.loadURL(new MFString('w.x3d'), new MFString());
        x.string = new MFString('b'); t.translation = new SFVec3f(1, 2, 3);
        Browser.createX3DFromURL(new MFString('i.x3d'));
      }
      function shutdown() {
        t.translation = new SFVec3f(3, 2, 1); x.string = new MFString('zz');
        Browser.currentScene.addRootNode(Browser.createX3DFromURL(new MFString('i.x3d')).rootNodes[0]);
      }]]></Script>
    <ROUTE fromNode='C' fromField='time' toNode='S' toField='f'/></Scene></X3D>)";
  std::set<std::string> reached;
  for (std::size_t call = 0; call < std::size(Reentry::kCalls); ++call) {
    CAPTURE(Reentry::kCalls[call].first);
    Reentry reentry;
    reentry.call = call;
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.scripts = 1;
    options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
    options.interaction = X3D_INTERACTION_ALL;
    options.enable_audio = 1;
    options.resource_handler = [](void *user, const char *, x3d_resource_kind,
                                  x3d_resource_reply *reply) -> x3d_resource_status {
      Reentry::from(user, "resource");
      const std::string child = "<X3D version='4.0'><Scene><Transform DEF='Q'/></Scene></X3D>";
      x3d_resource_reply_data(reply, reinterpret_cast<const uint8_t *>(child.data()), child.size());
      return X3D_RESOURCE_STATUS_READY;
    };
    options.resource_user = &reentry;
    options.glyph_handler = [](void *user, const x3d_glyph_request *, x3d_glyph_metrics *) -> x3d_glyph_status {
      Reentry::from(user, "glyph");
      return X3D_GLYPH_READY;
    };
    options.glyph_user = &reentry;
    options.browser_handler = [](void *user, const x3d_browser_request *) { Reentry::from(user, "browser"); };
    options.browser_user = &reentry;
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    const x3d_node *transform = nullptr;
    REQUIRE(x3d_session_find_def(session, "T", &transform) == X3D_OK);
    x3d_listener_id listener = 0;
    REQUIRE(x3d_session_add_field_listener(
                session, transform, "translation",
                [](void *user, const x3d_node *, const char *, const x3d_value *) { Reentry::from(user, "listener"); },
                &reentry, &listener) == X3D_OK);
    reentry.session = session;
    for (int tick = 0; tick < 3; ++tick) {
      CHECK(x3d_session_tick(session, tick * 0.1) == X3D_OK);
      x3d_delta *delta = nullptr;
      REQUIRE(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_OK);
      x3d_delta_free(delta);
    }
    CHECK(x3d_session_destroy(session) == X3D_OK);
    for (const auto &answers : reentry.answers) {
      CAPTURE(answers.first);
      reached.insert(answers.first);
      for (const x3d_status status : answers.second) {
        CAPTURE(status);
        // The first four would change the session; the rest may be answered.
        CHECK((status == X3D_ERR_BUSY || (call >= 4 && status == X3D_OK)));
      }
    }
  }
  CHECK(reached == std::set<std::string>{"browser", "glyph", "listener", "resource"});
}

TEST_CASE("C API: without a browser handler loadURL throws in script code") {
  if (!x3d_test_build().script_engine) return;
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene><Transform DEF='A'/>"
      "<Script DEF='S'><field name='out' type='SFVec3f' accessType='outputOnly'/>"
      "<![CDATA[ecmascript: function initialize() {"
      " try { Browser.loadURL('next.x3d'); } catch (e) { out = new SFVec3f(3, 0, 0); } }]]>"
      "</Script><ROUTE fromNode='S' fromField='out' toNode='A' toField='translation'/>"
      "</Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) ==
          X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = 1;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(translationX(session, "A") == 3);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: replacement world URL selects its startup camera without scripts") {
  const std::string xml = R"(<X3D profile='Interactive' version='4.0'><Scene>
    <Viewpoint DEF='First' position='0 0 10'/>
    <Viewpoint DEF='Named' position='0 0 30' jump='false'/>
  </Scene></X3D>)";
  const std::string incompatible = "<X3D profile='Full' version='4.0'><Scene/></X3D>";
  for (const char *fragment : {"#Named", "#Missing"}) {
    const std::string url = std::string("https://example.test/worlds/replacement.x3d") + fragment;
    CAPTURE(url);
    const std::string link = R"(<X3D profile='Interactive' version='4.0'><Scene>
      <Viewpoint position='0 0 10'/>
      <Anchor DEF='Link' parameter='"target=_self"'
          url='"a.x3d" "b.x3d" "c.x3d" "d.x3d" "e.x3d" "f.x3d" "g.x3d" "h.x3d"
               "pending.x3d" ")" + url + R"(" "unused.x3d"'>
        <Shape><Box/></Shape>
      </Anchor></Scene></X3D>)";
    x3d_doc *origin = nullptr;
    REQUIRE(x3d_test_load(link.data(), link.size(), X3D_ENCODING_XML, "/start", nullptr, nullptr, &origin) == X3D_OK);
    struct Navigation {
      std::vector<size_t> attempts;
      std::string accepted;
      bool pending = true;
      x3d_session *source = nullptr;
      x3d_doc *rejected = nullptr;
      x3d_doc *replacement = nullptr;
    } navigation;
    REQUIRE(x3d_test_load(incompatible.data(), incompatible.size(), X3D_ENCODING_XML,
                                nullptr, nullptr, nullptr, &navigation.rejected) == X3D_OK);
    REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr,
                                &navigation.replacement) == X3D_OK);
    x3d_session_options opening{};
    opening.struct_size = sizeof opening;
    opening.interaction = X3D_INTERACTION_ALL;
    opening.anchor_user = &navigation;
    opening.anchor_handler = [](void *user, const x3d_anchor_activation *activation,
                                          size_t candidate) -> x3d_resource_status {
      auto &state = *static_cast<Navigation *>(user);
      REQUIRE(activation->url_count == 11);
      REQUIRE(activation->parameter_count == 1);
      CHECK(activation->anchor != nullptr);
      CHECK(std::string_view(activation->base_url) == std::filesystem::absolute("/start").string());
      CHECK(std::string_view(activation->parameters[0].data,
                             activation->parameters[0].size) == "target=_self");
      state.attempts.push_back(candidate);
      if (candidate == 0) {
        CHECK(x3d_session_check_anchor_world(state.source, state.rejected) == X3D_ERR_UNSUPPORTED);
        return X3D_RESOURCE_STATUS_READY; // The SDK still rejects a candidate it found incompatible.
      }
      if (candidate == 8 && state.pending) return X3D_RESOURCE_STATUS_PENDING;
      if (candidate != 9) return X3D_RESOURCE_STATUS_FAILED;
      REQUIRE(x3d_session_check_anchor_world(state.source, state.replacement) == X3D_OK);
      state.accepted.assign(activation->urls[candidate].data, activation->urls[candidate].size);
      return X3D_RESOURCE_STATUS_READY;
    };
    x3d_session *old = nullptr;
    REQUIRE(x3d_session_create(&origin, &opening, &old) == X3D_OK);
    navigation.source = old;
    CHECK(x3d_session_check_anchor_world(old, navigation.replacement) == X3D_ERR_ARGUMENT);
    REQUIRE(x3d_session_tick(old, 0) == X3D_OK);
    x3d_pointer pointer{};
    pointer.struct_size = sizeof pointer;
    pointer.ray_origin[2] = 10;
    pointer.ray_direction[2] = -1;
    pointer.present = 1;
    pointer.button = 1;
    REQUIRE(x3d_session_set_pointer(old, &pointer) == X3D_OK);
    REQUIRE(x3d_session_tick(old, 1) == X3D_OK);
    pointer.button = 0;
    REQUIRE(x3d_session_set_pointer(old, &pointer) == X3D_OK);
    REQUIRE(x3d_session_tick(old, 2) == X3D_OK);
    CHECK(navigation.attempts == std::vector<size_t>{0, 1, 2, 3, 4, 5, 6, 7, 8});
    CHECK(navigation.accepted.empty());
    navigation.pending = false;
    REQUIRE(x3d_session_tick(old, 3) == X3D_OK);
    CHECK(navigation.attempts == std::vector<size_t>{0, 1, 2, 3, 4, 5, 6, 7, 8, 8, 9});
    CHECK(navigation.accepted == url);
    REQUIRE(x3d_session_destroy(old) == X3D_OK);
    x3d_doc_free(navigation.rejected);

    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.world_url = navigation.accepted.c_str();
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&navigation.replacement, &options, &session) == X3D_OK);
    x3d_camera_data camera{};
    REQUIRE(x3d_session_camera(session, &camera, sizeof camera) == X3D_OK);
    CHECK(camera.view[14] == doctest::Approx(std::string_view(fragment) == "#Named" ? -30 : -10));
    REQUIRE(x3d_session_destroy(session) == X3D_OK);
  }
}

namespace {

// The reasons of every Inline load a world reports, over a few ticks.
std::vector<x3d_resource_reason> loadReasons(Host &host, const std::string &xml) {
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, "https://example.test", fetch, &host,
                        &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  for (int i = 0; i < 4; ++i) REQUIRE(x3d_session_tick(session, i * 0.1) == X3D_OK);
  size_t cursor = 0, count = 0;
  x3d_resource_diagnostics *list = nullptr;
  REQUIRE(x3d_session_inline_diagnostics(session, &cursor, &list) == X3D_OK);
  REQUIRE(x3d_resource_diagnostics_count(list, &count) == X3D_OK);
  std::vector<x3d_resource_reason> reasons;
  for (size_t i = 0; i < count; ++i) {
    x3d_resource_diagnostic d{};
    REQUIRE(x3d_resource_diagnostics_at(list, i, &d, sizeof d) == X3D_OK);
    CHECK(d.detail.size > 0);
    reasons.push_back(d.reason);
  }
  x3d_resource_diagnostics_free(list);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  return reasons;
}

bool has(const std::vector<x3d_resource_reason> &reasons, x3d_resource_reason reason) {
  return std::find(reasons.begin(), reasons.end(), reason) != reasons.end();
}

} // namespace

TEST_CASE("C API: a load report says why the resource was refused") {
  Host host;
  SUBCASE("a document that loads itself is a cycle") {
    host.delivered["https://example.test/loop.x3d"] =
        "<X3D profile='Full' version='4.0'><Scene><Inline url='\"loop.x3d\"'/></Scene></X3D>";
    CHECK(has(loadReasons(host, "<X3D profile='Full' version='4.0'><Scene>"
                                "<Inline url='\"loop.x3d\"'/></Scene></X3D>"),
              X3D_RESOURCE_REASON_CYCLE));
  }
  SUBCASE("content above the containing profile is a capability mismatch") {
    host.delivered["https://example.test/big.x3d"] =
        "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
    CHECK(has(loadReasons(host, "<X3D profile='Interactive' version='4.0'><head>"
                                "<component name='Networking' level='3'/></head><Scene>"
                                "<Inline url='\"big.x3d\"'/></Scene></X3D>"),
              X3D_RESOURCE_REASON_CAPABILITY_MISMATCH));
  }
  SUBCASE("a mistake inside the fetched document names its source") {
    host.delivered["https://example.test/typo.x3d"] =
        "<X3D profile='Full' version='4.0'><Scene><Transform translation='a b c'/>"
        "<Shape><Box colour='1 0 0'/></Shape></Scene></X3D>";
    CHECK(has(loadReasons(host, "<X3D profile='Full' version='4.0'><Scene>"
                                "<Inline url='\"typo.x3d\"'/></Scene></X3D>"),
              X3D_RESOURCE_REASON_SOURCE));
  }
  SUBCASE("an EXTERNPROTO that disagrees with its PROTO is an interface mismatch") {
    host.delivered["https://example.test/proto.x3d"] =
        "<X3D profile='Full' version='4.0'><Scene><ProtoDeclare name='P'><ProtoInterface>"
        "<field name='a' type='SFFloat' accessType='initializeOnly' value='1'/></ProtoInterface>"
        "<ProtoBody><Group/></ProtoBody></ProtoDeclare></Scene></X3D>";
    host.delivered["https://example.test/user.x3d"] =
        "<X3D profile='Full' version='4.0'><Scene><ExternProtoDeclare name='P' url='\"proto.x3d#P\"'>"
        "<field name='a' type='SFVec3f' accessType='initializeOnly'/></ExternProtoDeclare>"
        "<ProtoInstance name='P'/></Scene></X3D>";
    CHECK(has(loadReasons(host, "<X3D profile='Full' version='4.0'><Scene>"
                                "<Inline url='\"user.x3d\"'/></Scene></X3D>"),
              X3D_RESOURCE_REASON_INTERFACE_MISMATCH));
  }
  SUBCASE("a document without the geometry an InlineGeometry names is malformed") {
    host.delivered["https://example.test/shapes.x3d"] =
        "<X3D profile='Full' version='4.0'><Scene><Shape><Box DEF='B'/></Shape></Scene></X3D>";
    CHECK(has(loadReasons(host, "<X3D profile='Full' version='4.1'><Scene><Shape>"
                                "<InlineGeometry url='\"shapes.x3d#Missing\"'/></Shape></Scene></X3D>"),
              X3D_RESOURCE_REASON_MALFORMED));
  }
}

TEST_CASE("C API: Browser.replaceWorld copies a world in a session without a resource handler") {
  if (!x3d_test_build().script_engine) return;
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene><Transform DEF='A' translation='5 0 0'/>"
      "<Script DEF='S' directOutput='true'><![CDATA[ecmascript: function initialize() {"
      " Browser.replaceWorld(new MFNode(Browser.currentScene.getNamedNode('A'))); }]]>"
      "</Script></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  WorldRequests seen;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = 1;
  options.browser_handler = onBrowserRequest;
  options.browser_user = &seen;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  REQUIRE(seen.worldStatus == X3D_OK);
  REQUIRE(seen.next != nullptr);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  x3d_session *next = nullptr;
  REQUIRE(x3d_session_create(&seen.next, nullptr, &next) == X3D_OK);
  REQUIRE(x3d_session_tick(next, 0) == X3D_OK);
  CHECK(translationX(next, "A") == 5);
  CHECK(x3d_session_destroy(next) == X3D_OK);
}
