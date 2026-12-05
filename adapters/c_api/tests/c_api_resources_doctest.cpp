// Host-fetched resources through x3d_resource_handler: a pending Inline loads
// on the tick its bytes arrive, a pending EXTERNPROTO makes the load pending,
// and a pending Script entry runs once it arrives.
#include "doctest/doctest.h"
#include "x3d/x3d_c.h"

#include <cstring>
#include <map>
#include <string>

namespace {

struct Host {
  std::map<std::string, std::string> delivered;
  std::map<std::string, int> asked;
};

x3d_resource_status fetch(void *user, const char *url, x3d_resource_kind kind,
                          const uint8_t **data, size_t *size) {
  auto &host = *static_cast<Host *>(user);
  CHECK((kind == X3D_RESOURCE_INLINE || kind == X3D_RESOURCE_EXTERNPROTO ||
         kind == X3D_RESOURCE_SCRIPT));
  ++host.asked[url];
  const auto it = host.delivered.find(url);
  if (it == host.delivered.end()) return X3D_RESOURCE_PENDING;
  *data = reinterpret_cast<const uint8_t *>(it->second.data());
  *size = it->second.size();
  return X3D_RESOURCE_READY;
}

size_t itemCount(x3d_session *session) {
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, &delta) == X3D_OK);
  x3d_render_changes changes{};
  REQUIRE(x3d_delta_view(delta, &changes) == X3D_OK);
  const size_t n = changes.added.count;
  x3d_delta_free(delta);
  return n;
}

} // namespace

TEST_CASE("C API: a host-fetched Inline loads when its bytes arrive") {
  Host host;
  const std::string xml = "<X3D profile='Full' version='4.0'><Scene>"
                          "<Inline url='\"child.x3d\"'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_doc_load_memory_with_resources(xml.data(), xml.size(), X3D_ENCODING_XML,
                                             "https://example.test/worlds", fetch, &host,
                                             &doc) == X3D_OK);
  // Pending is not a failure.
  x3d_diagnostics *diagnostics = nullptr;
  REQUIRE(x3d_doc_validate(doc, &diagnostics) == X3D_OK);
  size_t count = 0;
  REQUIRE(x3d_diagnostics_count(diagnostics, &count) == X3D_OK);
  for (size_t i = 0; i < count; ++i) {
    x3d_diagnostic d{};
    REQUIRE(x3d_diagnostics_get(diagnostics, i, &d) == X3D_OK);
    CHECK(d.category != X3D_DIAGNOSTIC_INLINE);
  }
  x3d_diagnostics_free(diagnostics);

  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(itemCount(session) == 0);
  CHECK(host.asked["https://example.test/worlds/child.x3d"] >= 2);

  host.delivered["https://example.test/worlds/child.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><Shape><Box/></Shape></Scene></X3D>";
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  CHECK(itemCount(session) == 1);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API: a pending EXTERNPROTO returns X3D_PENDING until its bytes arrive") {
  Host host;
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<ExternProtoDeclare name='Ball' url='\"ball.x3d#Ball\"'/>"
      "<ProtoInstance name='Ball'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  CHECK(x3d_doc_load_memory_with_resources(xml.data(), xml.size(), X3D_ENCODING_XML,
                                           "https://example.test/worlds", fetch, &host,
                                           &doc) == X3D_PENDING);
  CHECK(doc == nullptr);
  CHECK(std::strstr(x3d_last_error(), "https://example.test/worlds/ball.x3d") != nullptr);

  host.delivered["https://example.test/worlds/ball.x3d"] =
      "<X3D profile='Full' version='4.0'><Scene><ProtoDeclare name='Ball'><ProtoBody>"
      "<Shape><Sphere/></Shape></ProtoBody></ProtoDeclare></Scene></X3D>";
  REQUIRE(x3d_doc_load_memory_with_resources(xml.data(), xml.size(), X3D_ENCODING_XML,
                                             "https://example.test/worlds", fetch, &host,
                                             &doc) == X3D_OK);
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &session) == X3D_OK);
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

TEST_CASE(
    "C API: scripts run on the linked engine and fetch through the handler") {
  if (!x3d_script_engine()) {
    x3d_doc *doc = nullptr;
    const std::string xml = "<X3D><Scene/></X3D>";
    REQUIRE(x3d_doc_load_memory(xml.data(), xml.size(), X3D_ENCODING_XML,
                                nullptr, &doc) == X3D_OK);
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.scripts = 1;
    x3d_session *session = nullptr;
    CHECK(x3d_session_create_with_options(&doc, &options, &session) ==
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
  REQUIRE(x3d_doc_load_memory_with_resources(
              xml.data(), xml.size(), X3D_ENCODING_XML,
              "https://example.test/worlds", fetch, &host, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.resource_handler = fetch;
  options.resource_user = &host;
  options.scripts = 1;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create_with_options(&doc, &options, &session) == X3D_OK);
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
