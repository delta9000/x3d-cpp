// x3d_session_options.script_host: the embedder's callbacks carry the X3DRC
// script-host stream. Here they forward to node_host.js over a process link,
// the way the browser build forwards to Workers.
#include "c_api_test_calls.hpp"
#include "x3drc/script_host.hpp"

#include <doctest/doctest.h>

#include <chrono>
#include <map>
#include <memory>
#include <string>

namespace {

using x3d::x3drc::ScriptHostLink;
using Clock = ScriptHostLink::Clock;

struct NodeHosts {
  std::map<std::uint64_t, std::unique_ptr<ScriptHostLink>> links;
  std::map<std::uint64_t, std::string> pending; // bytes read but not yet handed over
  std::uint64_t next = 1;
  int opened = 0, killed = 0;
};

Clock::time_point deadline(double ms) {
  if (ms < 0) return Clock::time_point::max();
  return Clock::now() + std::chrono::duration_cast<Clock::duration>(std::chrono::duration<double, std::milli>(ms));
}

x3d_script_io toC(ScriptHostLink::Io io) {
  switch (io) {
  case ScriptHostLink::Io::Ok: return X3D_SCRIPT_IO_OK;
  case ScriptHostLink::Io::Timeout: return X3D_SCRIPT_IO_TIMEOUT;
  case ScriptHostLink::Io::Broken: return X3D_SCRIPT_IO_BROKEN;
  default: return X3D_SCRIPT_IO_CLOSED;
  }
}

int32_t openHost(void *user, uint64_t *link) {
  auto &hosts = *static_cast<NodeHosts *>(user);
  auto process = x3d::x3drc::makeProcessLink({X3DRC_NODE, X3DRC_NODE_HOST});
  std::string error;
  if (!process->open(error)) return -1;
  *link = hosts.next++;
  hosts.links[*link] = std::move(process);
  ++hosts.opened;
  return 0;
}

x3d_script_io writeHost(void *user, uint64_t link, const uint8_t *bytes, size_t size, double ms) {
  auto &hosts = *static_cast<NodeHosts *>(user);
  auto it = hosts.links.find(link);
  if (it == hosts.links.end()) return X3D_SCRIPT_IO_CLOSED;
  return toC(it->second->write(std::string_view(reinterpret_cast<const char *>(bytes), size), deadline(ms)));
}

x3d_script_io readHost(void *user, uint64_t link, uint8_t *into, size_t capacity, size_t *size, double ms) {
  auto &hosts = *static_cast<NodeHosts *>(user);
  auto it = hosts.links.find(link);
  if (it == hosts.links.end()) return X3D_SCRIPT_IO_CLOSED;
  std::string &got = hosts.pending[link];
  if (got.empty()) {
    const auto io = it->second->read(got, deadline(ms));
    if (io != ScriptHostLink::Io::Ok) return toC(io);
  }
  *size = got.copy(reinterpret_cast<char *>(into), capacity);
  got.erase(0, *size);
  return X3D_SCRIPT_IO_OK;
}

void closeHost(void *user, uint64_t link, uint8_t kill) {
  auto &hosts = *static_cast<NodeHosts *>(user);
  auto it = hosts.links.find(link);
  if (it == hosts.links.end()) return;
  it->second->close(kill != 0);
  hosts.links.erase(it);
  hosts.pending.erase(link);
  if (kill) ++hosts.killed;
}

x3d_session *start(const std::string &xml, NodeHosts &hosts, uint32_t budgetMs) {
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  static x3d_script_host host{};
  host = {};
  host.struct_size = sizeof host;
  host.open = openHost;
  host.write = writeHost;
  host.read = readHost;
  host.close = closeHost;
  host.user = &hosts;
  host.call_budget_ms = budgetMs;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = 1;
  options.script_host = &host;
  x3d_session *session = nullptr;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  return session;
}

float translationX(x3d_session *session, const char *def) {
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, def, &node) == X3D_OK);
  x3d_field_value *value = nullptr;
  REQUIRE(x3d_session_get_field(session, node, "translation", &value) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(value, &view) == X3D_OK);
  const float x = static_cast<const float *>(view.data)[0];
  x3d_field_value_free(value);
  return x;
}

} // namespace

TEST_CASE("C API script host: Scripts run behind the embedder's callbacks") {
  NodeHosts hosts;
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Transform DEF='A'/><Transform DEF='B'/>"
      "<Script DEF='S1'><field name='out' type='SFVec3f' accessType='outputOnly'/>"
      "<![CDATA[ecmascript: function initialize() { out = new SFVec3f(1, 0, 0); }]]></Script>"
      "<Script DEF='S2'><field name='out' type='SFVec3f' accessType='outputOnly'/>"
      "<![CDATA[ecmascript: function initialize() { out = new SFVec3f(typeof document + typeof fetch === "
      "'undefinedundefined' ? 2 : 0, 0, 0); }]]></Script>"
      "<ROUTE fromNode='S1' fromField='out' toNode='A' toField='translation'/>"
      "<ROUTE fromNode='S2' fromField='out' toNode='B' toField='translation'/>"
      "</Scene></X3D>";
  x3d_session *session = start(xml, hosts, c_api_test::kPatientScriptBudgetMs);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(translationX(session, "A") == 1);
  CHECK(translationX(session, "B") == 2);
  CHECK(hosts.opened == 2); // one host per Script
  CHECK(x3d_session_destroy(session) == X3D_OK);
  CHECK(hosts.links.empty());
}

TEST_CASE("C API script host: an overrunning call is killed and the session goes on") {
  NodeHosts hosts;
  const std::string xml =
      "<X3D profile='Full' version='4.0'><Scene>"
      "<Transform DEF='A'/><TimeSensor DEF='T' loop='true' cycleInterval='1'/>"
      "<Script DEF='Spin'><field name='tick' type='SFTime' accessType='inputOnly'/>"
      "<field name='out' type='SFVec3f' accessType='outputOnly'/>"
      "<![CDATA[ecmascript: var n = 0; function tick(v) { n++; if (n == 2) { for (;;) {} } "
      "out = new SFVec3f(n, 0, 0); }]]></Script>"
      "<ROUTE fromNode='T' fromField='time' toNode='Spin' toField='tick'/>"
      "<ROUTE fromNode='Spin' fromField='out' toNode='A' toField='translation'/>"
      "</Scene></X3D>";
  // The budget also covers the calls that must finish, so it is not tight.
  x3d_session *session = start(xml, hosts, 1000);
  REQUIRE(x3d_session_tick(session, 0.1) == X3D_OK);
  CHECK(translationX(session, "A") == 1);
  const auto before = Clock::now();
  REQUIRE(x3d_session_tick(session, 0.2) == X3D_OK); // n == 2 spins
  CHECK(Clock::now() - before < std::chrono::seconds(30)); // not a hang, though a machine may stall
  CHECK(hosts.killed == 1);
  CHECK(translationX(session, "A") == 1);
  REQUIRE(x3d_session_tick(session, 0.3) == X3D_OK); // restarted, state lost: n == 1
  CHECK(translationX(session, "A") == 1);
  REQUIRE(x3d_session_tick(session, 0.4) == X3D_OK); // n == 2 again: killed again
  CHECK(hosts.killed == 2);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API script host: a host needs every callback") {
  const char xml[] = "<X3D><Scene/></X3D>";
  int32_t (*const open)(void *, uint64_t *) = openHost;
  for (int missing = 0; missing < 4; ++missing) {
    CAPTURE(missing);
    NodeHosts hosts;
    x3d_script_host host{sizeof(x3d_script_host), open, writeHost, readHost, closeHost, &hosts, 0};
    if (missing == 0) host.open = nullptr;
    if (missing == 1) host.write = nullptr;
    if (missing == 2) host.read = nullptr;
    if (missing == 3) host.close = nullptr;
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.scripts = 1;
    options.script_host = &host;
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session *session = nullptr;
    CHECK(x3d_session_create(&doc, &options, &session) == X3D_ERR_ARGUMENT);
    CHECK(session == nullptr);
    x3d_doc_free(doc);
  }
}

TEST_CASE("C API script host: a host that fails to start or breaks its stream leaves the scene running") {
  struct Bad {
    x3d_script_io answer;
    bool starts;
    int closed = 0;
  };
  for (Bad bad : {Bad{X3D_SCRIPT_IO_OK, false}, Bad{X3D_SCRIPT_IO_BROKEN, true},
                  Bad{X3D_SCRIPT_IO_CLOSED, true}, Bad{X3D_SCRIPT_IO_TIMEOUT, true},
                  Bad{x3d_script_io(99), true}}) {
    CAPTURE(bad.answer);
    CAPTURE(bad.starts);
    x3d_script_host host{};
    host.struct_size = sizeof host;
    host.open = [](void *user, uint64_t *link) -> int32_t {
      *link = 7;
      return static_cast<Bad *>(user)->starts ? 0 : 1;
    };
    host.write = [](void *user, uint64_t, const uint8_t *, size_t, double) {
      return static_cast<Bad *>(user)->answer;
    };
    host.read = [](void *user, uint64_t, uint8_t *, size_t, size_t *size, double) {
      *size = 0;
      return static_cast<Bad *>(user)->answer;
    };
    host.close = [](void *user, uint64_t link, uint8_t) {
      CHECK(link == 7);
      ++static_cast<Bad *>(user)->closed;
    };
    host.user = &bad;
    host.call_budget_ms = 20;
    x3d_session_options options{};
    options.struct_size = sizeof options;
    options.scripts = 1;
    options.script_host = &host;
    const char xml[] = "<X3D profile='Full' version='4.0'><Scene><Transform DEF='T'/><Script>"
                       "<![CDATA[ecmascript: function initialize() {} ]]></Script></Scene></X3D>";
    x3d_doc *doc = nullptr;
    REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
    x3d_session *session = nullptr;
    REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
    for (int i = 0; i < 6; ++i) CHECK(x3d_session_tick(session, i) == X3D_OK);
    x3d_buffer log{};
    REQUIRE(x3d_session_script_log(session, &log) == X3D_OK);
    // The Script's author learns why it does not run.
    CHECK(std::string(reinterpret_cast<const char *>(log.data), log.size).find("Script error: script host: ") !=
          std::string::npos);
    x3d_buffer_free(&log);
    CHECK(x3d_session_destroy(session) == X3D_OK);
    CHECK((bad.closed > 0) == bad.starts);
  }
}
