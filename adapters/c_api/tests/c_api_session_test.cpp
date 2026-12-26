#include "c_api_test_calls.hpp"

#include "doctest/doctest.h"

#include <chrono>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <thread>

#include "../../x3drc/src/socket.hpp"

#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#endif

using namespace c_api_test;

TEST_SUITE_BEGIN("c_api_session");

TEST_CASE("C API reads and queues each SF and MF value representation") {
  CHECK(x3d_c_test_values() == 0);
}
TEST_CASE("C API reentrant listeners, routed input and render deltas") {
  CHECK(x3d_c_test_runtime() == 0);
}

TEST_CASE("C API rejects foreign and detached node bindings") {
  CHECK(x3d_c_test_retirement() == 0);
}
TEST_CASE("C API reports its version and build features") {
  x3d_build_info info{};
  CHECK(x3d_get_build_info(nullptr, sizeof info) == X3D_ERR_ARGUMENT);
  CHECK(x3d_get_build_info(&info, 0) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_get_build_info(&info, sizeof info) == X3D_OK);
  CHECK(info.abi_major == X3D_C_API_VERSION);
  CHECK(info.abi_minor == x3d_abi_minor());
  REQUIRE(info.sdk_version != nullptr);
  CHECK(std::strlen(info.sdk_version) > 0);
  CHECK(((info.features & X3D_FEATURE_SCRIPT_ENGINE) != 0) == (info.script_engine != nullptr));
  CHECK(((info.features & X3D_FEATURE_PHYSICS) != 0) == (info.physics_backend != nullptr));
}

TEST_CASE("C API output structs: the caller's size bounds what is written") {
  // A host built against a shorter struct gets only what fits.
  x3d_build_info older{};
  older.sdk_version = "untouched";
  REQUIRE(x3d_get_build_info(&older, offsetof(x3d_build_info, sdk_version)) == X3D_OK);
  CHECK(older.abi_minor == X3D_C_API_MINOR);
  CHECK(std::string(older.sdk_version) == "untouched");
  // A host built against a longer one reads zero in the members this library lacks.
  struct {
    x3d_build_info known;
    uint64_t added[2];
  } newer{{}, {1, 2}};
  REQUIRE(x3d_get_build_info(&newer.known, sizeof newer) == X3D_OK);
  CHECK(newer.known.abi_major == X3D_C_API_VERSION);
  CHECK(newer.added[0] == 0);
  CHECK(newer.added[1] == 0);
  // A failure zeroes the whole size.
  newer.added[0] = 1;
  CHECK(x3d_diagnostics_at(nullptr, 0, reinterpret_cast<x3d_diagnostic *>(&newer), sizeof newer) ==
        X3D_ERR_ARGUMENT);
  CHECK(newer.known.abi_major == 0);
  CHECK(newer.added[0] == 0);
}

TEST_CASE("C API: X3DRC availability and listener arguments") {
  x3d_build_info info{};
  REQUIRE(x3d_get_build_info(&info, sizeof info) == X3D_OK);
  const char xml[] = "<X3D><Scene/></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  uint16_t port = 42;
  CHECK(x3d_session_x3drc_listen(session, "policy.json", nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_x3drc_listen(session, nullptr, &port) == X3D_ERR_ARGUMENT);
  CHECK(port == 0);
  CHECK(x3d_session_x3drc_listen_text(session, "{}", nullptr) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_x3drc_listen_text(session, nullptr, &port) == X3D_ERR_ARGUMENT);
  if (info.features & X3D_FEATURE_X3DRC) {
    CHECK(x3d_session_x3drc_listen(session, "", &port) == X3D_ERR_ARGUMENT);
    CHECK(x3d_session_x3drc_disconnect(session) == X3D_OK);
  } else {
    CHECK(x3d_session_x3drc_listen(session, "policy.json", &port) == X3D_ERR_UNSUPPORTED);
    CHECK(x3d_session_x3drc_listen_text(session, "{}", &port) == X3D_ERR_UNSUPPORTED);
    CHECK(x3d_session_x3drc_disconnect(session) == X3D_ERR_UNSUPPORTED);
  }
  CHECK(x3d_session_tick(session, 1) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

namespace net = x3d::x3drc::net;

namespace {

// A raw loopback WebSocket client: upgrade, then masked text frames.
net::Socket remoteConnect(uint16_t port) {
  static const net::Library library;
  const net::Socket fd = net::open(AF_INET, SOCK_STREAM, 0);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  REQUIRE(::connect(fd, reinterpret_cast<sockaddr *>(&a), sizeof a) == 0);
  const std::string req = "GET /x3drc HTTP/1.1\r\nHost: 127.0.0.1\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                          "Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n"
                          "Sec-WebSocket-Protocol: x3drc.0\r\n\r\n";
  REQUIRE(net::send(fd, req.data(), req.size()) == static_cast<std::ptrdiff_t>(req.size()));
  std::string head;
  char c;
  while (head.find("\r\n\r\n") == std::string::npos && net::recv(fd, &c, 1) == 1) head += c;
  REQUIRE(head.find(" 101 ") != std::string::npos);
  return fd;
}

void remoteSend(net::Socket fd, const std::string &payload) {
  const std::size_t n = payload.size();
  REQUIRE(n < 65536);
  std::string f(1, static_cast<char>(0x81));
  if (n < 126) {
    f += static_cast<char>(0x80 | n);
  } else {
    f += static_cast<char>(0x80 | 126);
    f += static_cast<char>(n >> 8);
    f += static_cast<char>(n & 0xFF);
  }
  f.append(4, '\0');
  f += payload;
  REQUIRE(net::send(fd, f.data(), f.size()) == static_cast<std::ptrdiff_t>(f.size()));
}

} // namespace

TEST_CASE("C API: a faulting X3DRC submission fails the session, names itself and can be released") {
  x3d_build_info info{};
  REQUIRE(x3d_get_build_info(&info, sizeof info) == X3D_OK);
  if (!(info.features & X3D_FEATURE_X3DRC)) return;
  const auto policy = std::filesystem::temp_directory_path() /
                      ("x3d_c_fault_policy_" + std::to_string(::getpid()) + ".json");
  std::ofstream(policy) << R"({"tokens": {"fault-test-token-0123456789abcdef": "admin"}})";
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "Root", &node) == X3D_OK);
  // The remote write reaches this listener after the tick has advanced.
  x3d_field_listener listener = [](void *, const x3d_node *, const char *, const x3d_value *) {
    throw std::runtime_error("remote callback failure");
  };
  x3d_listener_id id = 0;
  REQUIRE(x3d_session_add_field_listener(session, node, "translation", listener, nullptr, &id) == X3D_OK);
  uint16_t port = 0;
  REQUIRE(x3d_session_x3drc_listen(session, policy.string().c_str(), &port) == X3D_OK);
  const net::Socket fd = remoteConnect(port);
  remoteSend(fd, R"({"jsonrpc":"2.0","id":1,"method":"session.hello","params":{"protocol":{"min":"0.1","max":"0.1"},"auth":{"token":"fault-test-token-0123456789abcdef"}}})");
  remoteSend(fd, R"({"jsonrpc":"2.0","id":2,"method":"update.submit","params":{"ops":[{"op":"set","at":"Root#translation","value":[1,2,3]}]}})");
  x3d_status status = X3D_OK;
  double now = 0;
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (status == X3D_OK && std::chrono::steady_clock::now() < deadline) {
    status = x3d_session_tick(session, now += 0.01);
    if (status == X3D_OK) std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  REQUIRE(status == X3D_ERR_INTERNAL);
  const std::string error = x3d_last_error();
  CHECK(error.starts_with("X3DRC submission faulted the session: submission "));
  CHECK(error.ends_with(": remote callback failure"));
  CHECK(error.find(" at tick ") != std::string::npos);
  CHECK(x3d_session_tick(session, now + 1) == X3D_ERR_SESSION_FAILED);
  x3d_status cause = X3D_OK;
  x3d_buffer message{};
  REQUIRE(x3d_session_failure(session, &cause, &message) == X3D_OK);
  CHECK(cause == X3D_ERR_INTERNAL);
  CHECK(textOf(message) == error);
  x3d_buffer_free(&message);
  // Release the client at once, as a host replacing the world would. The
  // fault notice queued during the failed tick must still reach it.
  CHECK(x3d_session_x3drc_disconnect(session) == X3D_OK);
  std::string received;
  char buf[4096];
  for (;;) {
    net::PollEntry p{fd, POLLIN, 0};
    if (net::poll(&p, 1, 5000) <= 0) break;
    const std::ptrdiff_t n = net::recv(fd, buf, sizeof buf);
    if (n <= 0) break;
    received.append(buf, static_cast<std::size_t>(n));
  }
  net::close(fd);
  CHECK(received.find(R"("state":"failed")") != std::string::npos);
  CHECK(received.find(R"("effects":"partialOrUnknown")") != std::string::npos);
  CHECK(x3d_session_destroy(session) == X3D_OK);
  std::filesystem::remove(policy);
}
TEST_CASE("C API: X3DRC refuses a policy without tokens or with unknown nodes and fields") {
  if (!(x3d_test_build().features & X3D_FEATURE_X3DRC)) return;
  const char xml[] = "<X3D profile='Full' version='4.0'><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const auto path = std::filesystem::temp_directory_path() /
                    ("x3d_c_bad_policy_" + std::to_string(::getpid()) + ".json");
  const std::string tokens = R"("tokens": {"policy-test-token-0123456789abcdef": "admin"})";
  for (const std::string &policy : {
           std::string("not json"), std::string("{}"), std::string(R"({"tokens": {}})"),
           "{" + tokens + R"(, "expose": [{"at": "Missing", "fields": ["*"]}]})",
           "{" + tokens + R"(, "expose": [{"type": "NoSuchNode", "fields": ["*"]}]})",
           "{" + tokens + R"(, "expose": [{"at": "Root", "fields": ["noSuchField"]}]})"}) {
    CAPTURE(policy);
    std::ofstream(path) << policy;
    uint16_t port = 42;
    CHECK(x3d_session_x3drc_listen(session, path.string().c_str(), &port) == X3D_ERR_ARGUMENT);
    CHECK(port == 0);
    port = 42;
    CHECK(x3d_session_x3drc_listen_text(session, policy.c_str(), &port) == X3D_ERR_ARGUMENT);
    CHECK(port == 0);
    CHECK(x3d_session_tick(session, 0) == X3D_OK); // the refusal leaves the session running
  }
  const std::string good = "{" + tokens + R"(, "expose": [{"at": "Root", "fields": ["translation"]}]})";
  std::ofstream(path) << good;
  uint16_t port = 0;
  CHECK(x3d_session_x3drc_listen(session, path.string().c_str(), &port) == X3D_OK);
  CHECK(port != 0);
  port = 0;
  CHECK(x3d_session_x3drc_listen_text(session, good.c_str(), &port) == X3D_OK);
  CHECK(port != 0);
  std::filesystem::remove(path);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API excludes StaticGroup descendants from live DEF lookup") {
  const char xml[] = "<X3D version='4.0' profile='Full'><Scene>"
                     "<StaticGroup DEF='Fixed'><Transform DEF='Hidden'/></StaticGroup>"
                     "<Transform DEF='Live'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  CHECK(x3d_session_find_def(session, "Hidden", &node) == X3D_ERR_NOT_FOUND);
  CHECK(node == nullptr);
  CHECK(x3d_session_find_def(session, "Fixed", &node) == X3D_OK);
  CHECK(x3d_session_find_def(session, "Live", &node) == X3D_OK);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API names nodes by path and finds them again") {
  const char xml[] = "<X3D version='4.0' profile='Full'><Scene>"
                     "<StaticGroup><Transform DEF='Hidden'/></StaticGroup>"
                     "<Group><Transform/><Transform DEF='A%B'><Shape/></Transform></Group>"
                     "</Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const auto pathOf = [&](const x3d_node *node) {
    x3d_buffer text{};
    REQUIRE(x3d_session_node_path(session, node, &text) == X3D_OK);
    std::string result = textOf(text);
    x3d_buffer_free(&text);
    return result;
  };

  // A DEF name escapes the reserved characters; a nameless node gets its position.
  const x3d_node *named = nullptr;
  REQUIRE(x3d_session_find_def(session, "A%B", &named) == X3D_OK);
  CHECK(pathOf(named) == "A%25B");
  const x3d_node *found = nullptr;
  REQUIRE(x3d_session_find_path(session, "A%25B", &found) == X3D_OK);
  CHECK(found == named);
  const x3d_node *shape = nullptr;
  REQUIRE(x3d_session_find_path(session, "/roots/1/children/1/children/0", &shape) == X3D_OK);
  CHECK(pathOf(shape) == "/roots/1/children/1/children/0");
  x3d_string type{};
  REQUIRE(x3d_session_node_type(session, shape, &type) == X3D_OK);
  CHECK(std::string(type.data, type.size) == "Shape");

  CHECK(x3d_session_find_path(session, "/roots/x", &found) == X3D_ERR_ARGUMENT);
  CHECK(std::string(x3d_last_error()).find("malformed path") != std::string::npos);
  CHECK(x3d_session_find_path(session, "A$B", &found) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_find_path(session, nullptr, &found) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_find_path(session, "/roots/9", &found) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_find_path(session, "/roots/0/children/0", &found) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_find_path(session, "Hidden", &found) == X3D_ERR_NOT_FOUND);
  x3d_buffer none{};
  CHECK(x3d_session_node_path(session, nullptr, &none) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API sessions move between threads and isolate last-error strings") {
  // ADR-0125: create on one thread, run Scripts and extract on a second, and
  // destroy on a third. Each thread keeps its own x3d_last_error text.
  const char xml[] = R"(<X3D><Scene>
    <Transform DEF='Root'/>
    <Script DEF='S'>
      <field name='go' type='SFInt32' accessType='inputOnly'/>
      <field name='depth' type='SFInt32' accessType='outputOnly'/>
      <![CDATA[ecmascript:
        function down(n) { return n === 0 ? 0 : 1 + down(n - 1); }
        function go(v) { depth = down(v); }
      ]]>
    </Script></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.scripts = x3d_test_build().script_engine != nullptr;
  options.script_call_budget_ms = c_api_test::kPatientScriptBudgetMs;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "Missing", &node) == X3D_ERR_NOT_FOUND);
  const std::string mainError = x3d_last_error();
  x3d_status tickStatus = X3D_ERR_INTERNAL, extractStatus = X3D_ERR_INTERNAL;
  int32_t depth = -1;
  std::string initialError, workerError;
  std::thread worker([&] {
    initialError = x3d_last_error();
    const x3d_node *script = nullptr;
    if (options.scripts) {
      CHECK(x3d_session_find_def(session, "S", &script) == X3D_OK);
      // Few enough to fit an unoptimized build on a 512 KiB macOS thread;
      // a limit left at the first thread's stack top fails at any depth.
      const int32_t levels = 20;
      const x3d_value go{X3D_SFINT32, 1, &levels};
      CHECK(x3d_session_post_event(session, script, "go", &go) == X3D_OK);
    }
    tickStatus = x3d_session_tick(session, 0);
    x3d_delta *delta = nullptr;
    extractStatus = x3d_session_snapshot(session, X3D_VIEW_NONE, &delta);
    x3d_delta_free(delta);
    if (script) {
      x3d_field_value *value = nullptr;
      if (x3d_session_get_field(session, script, "depth", &value) == X3D_OK) {
        x3d_value view{};
        if (x3d_field_value_view(value, &view) == X3D_OK && view.count == 1)
          depth = *static_cast<const int32_t *>(view.data);
        x3d_field_value_free(value);
      }
    }
    CHECK(x3d_session_find_path(session, "A$B", &node) == X3D_ERR_ARGUMENT);
    workerError = x3d_last_error();
  });
  worker.join();
  CHECK(initialError.empty());
  CHECK(tickStatus == X3D_OK);
  CHECK(extractStatus == X3D_OK);
  if (options.scripts) CHECK(depth == 20); // the stack limit moved with the thread
  CHECK_FALSE(workerError.empty());
  CHECK(workerError != mainError);
  CHECK(mainError == x3d_last_error());
  x3d_status destroyed = X3D_ERR_INTERNAL;
  std::thread([&] { destroyed = x3d_session_destroy(session); }).join();
  CHECK(destroyed == X3D_OK);
}

TEST_CASE("C API reports a call that meets another thread's call as busy") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *root = nullptr;
  REQUIRE(x3d_session_find_def(session, "Root", &root) == X3D_OK);
  struct Probe {
    x3d_session *session;
    const x3d_node *root;
    x3d_status other = X3D_OK, otherDestroy = X3D_OK, reentry = X3D_ERR_INTERNAL;
    x3d_status listen = X3D_OK, disconnect = X3D_OK;
  } probe{session, root};
  // The listener runs inside the tick: a call from it on the same thread
  // re-enters, and calls from another thread meanwhile are refused.
  x3d_field_listener listener = [](void *user, const x3d_node *, const char *, const x3d_value *) {
    auto &p = *static_cast<Probe *>(user);
    const x3d_node *found = nullptr;
    p.reentry = x3d_session_find_def(p.session, "Root", &found);
    uint16_t port = 0;
    p.listen = x3d_session_x3drc_listen(p.session, "policy.json", &port);
    p.disconnect = x3d_session_x3drc_disconnect(p.session);
    std::thread([&p] {
      const x3d_node *again = nullptr;
      p.other = x3d_session_find_def(p.session, "Root", &again);
      p.otherDestroy = x3d_session_destroy(p.session);
    }).join();
  };
  x3d_listener_id id = 0;
  REQUIRE(x3d_session_add_field_listener(session, root, "translation", listener, &probe, &id) ==
          X3D_OK);
  const float translation[] = {1, 2, 3};
  const x3d_value value{X3D_SFVEC3F, 1, translation};
  REQUIRE(x3d_session_set_field(session, root, "translation", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(probe.reentry == X3D_OK);
  CHECK(probe.listen == X3D_ERR_BUSY);
  CHECK(probe.disconnect == X3D_ERR_BUSY);
  CHECK(probe.other == X3D_ERR_BUSY);
  CHECK(probe.otherDestroy == X3D_ERR_BUSY);
  // Once the tick returns, the other thread may call again.
  std::thread([&] {
    const x3d_node *again = nullptr;
    CHECK(x3d_session_find_def(session, "Root", &again) == X3D_OK);
  }).join();
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API contains native exceptions and retires a partially advanced session") {
  const char xml[] = "<X3D><Scene><Transform DEF='Root'/></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "Root", &node) == X3D_OK);
  x3d_listener_id id = 0;
  x3d_field_listener listener = [](void *, const x3d_node *, const char *, const x3d_value *) {
    throw std::runtime_error("test callback failure");
  };
  REQUIRE(x3d_session_add_field_listener(session, node, "translation", listener, nullptr, &id) ==
          X3D_OK);
  const float translation[] = {1, 2, 3};
  const x3d_value value{X3D_SFVEC3F, 1, translation};
  REQUIRE(x3d_session_set_field(session, node, "translation", &value) == X3D_OK);
  x3d_status cause = X3D_ERR_ARGUMENT;
  x3d_buffer message{};
  REQUIRE(x3d_session_failure(session, &cause, &message) == X3D_OK);
  CHECK(cause == X3D_OK);
  CHECK(message.size == 0);
  x3d_buffer_free(&message);
  CHECK(x3d_session_tick(session, 0) == X3D_ERR_INTERNAL);
  CHECK(std::strcmp(x3d_last_error(), "test callback failure") == 0);
  CHECK(x3d_session_tick(session, 1) == X3D_ERR_SESSION_FAILED);
  CHECK(std::string(x3d_last_error()) ==
        "session failed and must be destroyed: test callback failure");
  x3d_delta *delta = nullptr;
  CHECK(x3d_session_delta(session, X3D_VIEW_NONE, &delta) == X3D_ERR_SESSION_FAILED);
  // Releasing remote clients is still allowed.
  x3d_build_info info{};
  REQUIRE(x3d_get_build_info(&info, sizeof info) == X3D_OK);
  CHECK(x3d_session_x3drc_disconnect(session) ==
        ((info.features & X3D_FEATURE_X3DRC) ? X3D_OK : X3D_ERR_UNSUPPORTED));
  // The first failure is kept; later refusals do not replace it.
  REQUIRE(x3d_session_failure(session, &cause, &message) == X3D_OK);
  CHECK(cause == X3D_ERR_INTERNAL);
  CHECK(textOf(message) == "test callback failure");
  x3d_buffer_free(&message);
  CHECK(x3d_session_failure(nullptr, &cause, &message) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_failure(session, nullptr, &message) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("An unset author field has no stored value and its session remains usable") {
  const char xml[] = R"(<X3D><Scene><Script DEF="S">
    <field name="signal" type="SFString" accessType="outputOnly"/>
    <field name="count" type="SFInt32" accessType="inputOutput" value="17"/>
    </Script></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *node = nullptr;
  REQUIRE(x3d_session_find_def(session, "S", &node) == X3D_OK);
  x3d_field_value *field = nullptr;
  CHECK(x3d_session_get_field(session, node, "signal", &field) == X3D_ERR_NOT_READABLE);
  CHECK(field == nullptr);
  REQUIRE(x3d_session_get_field(session, node, "count", &field) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(field, &view) == X3D_OK);
  REQUIRE(view.type == X3D_SFINT32);
  CHECK(*static_cast<const int32_t *>(view.data) == 17);
  x3d_field_value_free(field);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("An active TimeSensor can reject queued C host input without notifying listeners") {
  const char xml[] = "<X3D><Scene><TimeSensor DEF='T' loop='true'/></Scene></X3D>trailing";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - sizeof "trailing", X3D_ENCODING_AUTO,
                              nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *timer = nullptr;
  REQUIRE(x3d_session_find_def(session, "T", &timer) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  const double future = 5;
  const x3d_value value{X3D_SFTIME, 1, &future};
  int calls = 0;
  x3d_listener_id listener;
  REQUIRE(x3d_session_add_field_listener(session, timer, "startTime",
      [](void *user, const x3d_node *, const char *, const x3d_value *) {
        ++*static_cast<int *>(user);
      }, &calls, &listener) == X3D_OK);
  REQUIRE(x3d_session_set_field(session, timer, "startTime", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  CHECK(calls == 0);
  x3d_field_value *read = nullptr;
  REQUIRE(x3d_session_get_field(session, timer, "startTime", &read) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(read, &view) == X3D_OK);
  REQUIRE(view.type == X3D_SFTIME);
  CHECK(*static_cast<const double *>(view.data) == 0);
  x3d_field_value_free(read);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API listeners accept output aliases and report the declared field name") {
  const char xml[] = R"(<X3D version='4.0' profile='Full'><Scene>
    <Transform DEF='T'/>
    <Script DEF='S'>
      <field name='level' type='SFInt32' accessType='initializeOnly' value='0'/>
      <field name='level_changed' type='SFFloat' accessType='inputOutput' value='0'/>
    </Script></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *t = nullptr, *s = nullptr;
  REQUIRE(x3d_session_find_def(session, "T", &t) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "S", &s) == X3D_OK);
  const auto hear = [](void *out, const x3d_node *, const char *field, const x3d_value *) {
    *static_cast<std::string *>(out) = field;
  };
  std::string moved, level;
  x3d_listener_id id = 0;
  CHECK(x3d_session_add_field_listener(session, t, "set_translation", hear, &moved, &id) == X3D_ERR_NOT_FOUND);
  REQUIRE(x3d_session_add_field_listener(session, t, "translation_changed", hear, &moved, &id) == X3D_OK);
  REQUIRE(x3d_session_add_field_listener(session, s, "level_changed", hear, &level, &id) == X3D_OK);
  float xyz[] = {1, 2, 3};
  const x3d_value position{X3D_SFVEC3F, 1, xyz}, reading{X3D_SFFLOAT, 1, xyz};
  REQUIRE(x3d_session_set_field(session, t, "translation", &position) == X3D_OK);
  REQUIRE(x3d_session_set_field(session, s, "level_changed", &reading) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);
  CHECK(moved == "translation");
  CHECK(level == "level_changed");
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API describes node types and fields") {
  const char xml[] =
      "<X3D><Scene><Transform DEF='T'/><Viewpoint DEF='V'/>"
      "<Script DEF='S'><field name='level' type='SFInt32' accessType='inputOutput' value='3'/>"
      "</Script></Scene></X3D>";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *t = nullptr, *v = nullptr, *script = nullptr;
  REQUIRE(x3d_session_find_def(session, "T", &t) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "V", &v) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "S", &script) == X3D_OK);
  x3d_string type{};
  REQUIRE(x3d_session_node_type(session, t, &type) == X3D_OK);
  CHECK(std::string(type.data, type.size) == "Transform");
  x3d_field_desc desc{};
  REQUIRE(x3d_session_find_field(session, t, "translation", &desc, sizeof desc) == X3D_OK);
  CHECK(std::string(desc.name) == "translation");
  CHECK(desc.type == X3D_SFVEC3F);
  CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
  REQUIRE(x3d_session_find_field(session, t, "children", &desc, sizeof desc) == X3D_OK);
  CHECK(desc.type == X3D_MFNODE);
  REQUIRE(x3d_session_find_field(session, v, "set_bind", &desc, sizeof desc) == X3D_OK);
  CHECK(desc.type == X3D_SFBOOL);
  CHECK(desc.access == X3D_ACCESS_INPUT_ONLY);
  CHECK(x3d_session_find_field(session, t, "nope", &desc, sizeof desc) == X3D_ERR_NOT_FOUND);
  size_t count = 0;
  REQUIRE(x3d_session_field_count(session, script, &count) == X3D_OK);
  REQUIRE(x3d_session_field_at(session, script, count - 1, &desc, sizeof desc) == X3D_OK);
  CHECK(std::string(desc.name) == "level");
  CHECK(desc.type == X3D_SFINT32);
  CHECK(x3d_session_field_at(session, script, count, &desc, sizeof desc) == X3D_ERR_NOT_FOUND);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API keeps valid font extents when queued inputs are outside their ranges") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Text DEF='Label' maxExtent='3'><FontStyle DEF='Font' size='2'/></Text></Shape>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *font = nullptr, *label = nullptr;
  REQUIRE(x3d_session_find_def(session, "Font", &font) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Label", &label) == X3D_OK);
  const float negative = -1, zero = 0;
  const x3d_value invalid = {X3D_SFFLOAT, 1, &negative};
  const x3d_value valid = {X3D_SFFLOAT, 1, &zero};
  REQUIRE(x3d_session_set_field(session, font, "size", &invalid) == X3D_OK);
  REQUIRE(x3d_session_post_event(session, label, "maxExtent", &invalid) == X3D_OK);
  REQUIRE(x3d_session_set_field(session, font, "spacing", &valid) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  const auto checkField = [&](const x3d_node *node, const char *name, float expected) {
    x3d_field_value *stored = nullptr;
    REQUIRE(x3d_session_get_field(session, node, name, &stored) == X3D_OK);
    x3d_value view{};
    REQUIRE(x3d_field_value_view(stored, &view) == X3D_OK);
    REQUIRE(view.type == X3D_SFFLOAT);
    REQUIRE(view.count == 1);
    CHECK(*static_cast<const float *>(view.data) == expected);
    x3d_field_value_free(stored);
  };
  checkField(font, "size", 2);
  checkField(font, "spacing", 0);
  checkField(label, "maxExtent", 3);
  REQUIRE(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API writes enum tokens, indexes the bound viewpoint and keeps cube-map faces") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint description='A'/>
    <Viewpoint DEF='B' description='B' position='0 0 5'/>
    <TextureBackground>
      <ComposedCubeMapTexture containerField='frontTexture'>
        <ImageTexture containerField='frontTexture' url='"f.png"'/>
        <ImageTexture containerField='backTexture' url='"b.png"'/>
      </ComposedCubeMapTexture>
    </TextureBackground>
    <Shape><Appearance DEF='App'/><Text DEF='Text'><FontStyle DEF='Font'/></Text></Shape>
  </Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.interaction = X3D_INTERACTION_ALL;
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0) == X3D_OK);

  // The bound viewpoint's index needs no earlier viewpoint enumeration.
  x3d_navigation_data nav{};
  REQUIRE(x3d_session_navigation(session, &nav, sizeof nav) == X3D_OK);
  CHECK(nav.bound_viewpoint == 0);
  REQUIRE(x3d_session_bind_viewpoint(session, 1) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 1) == X3D_OK);
  REQUIRE(x3d_session_navigation(session, &nav, sizeof nav) == X3D_OK);
  CHECK(nav.bound_viewpoint == 1);

  // SFEnum and MFEnum writes; unknown tokens and type mismatches are rejected.
  const x3d_node *app = nullptr, *font = nullptr;
  REQUIRE(x3d_session_find_def(session, "App", &app) == X3D_OK);
  REQUIRE(x3d_session_find_def(session, "Font", &font) == X3D_OK);
  const x3d_string blend = {"BLEND", 5}, bogus = {"BOGUS", 5};
  const x3d_string justify[] = {{"MIDDLE", 6}, {"BEGIN", 5}};
  const x3d_value sfEnum = {X3D_SFENUM, 1, &blend};
  const x3d_value unknown = {X3D_SFENUM, 1, &bogus};
  const x3d_value asString = {X3D_SFSTRING, 1, &blend};
  const x3d_value twoTokens = {X3D_SFENUM, 2, justify};
  const x3d_value mfEnum = {X3D_MFENUM, 2, justify};
  CHECK(x3d_session_set_field(session, app, "alphaMode", &unknown) == X3D_ERR_ARGUMENT);
  CHECK(x3d_session_set_field(session, app, "alphaMode", &asString) == X3D_ERR_TYPE);
  CHECK(x3d_session_set_field(session, app, "alphaMode", &twoTokens) == X3D_ERR_ARGUMENT);
  REQUIRE(x3d_session_set_field(session, app, "alphaMode", &sfEnum) == X3D_OK);
  REQUIRE(x3d_session_post_event(session, font, "justify", &mfEnum) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 2) == X3D_OK);
  x3d_field_value *stored = nullptr;
  x3d_value view{};
  REQUIRE(x3d_session_get_field(session, app, "alphaMode", &stored) == X3D_OK);
  REQUIRE(x3d_field_value_view(stored, &view) == X3D_OK);
  REQUIRE(view.count == 1);
  const auto *token = static_cast<const x3d_string *>(view.data);
  CHECK(std::string(token->data, token->size) == "BLEND");
  x3d_field_value_free(stored);
  REQUIRE(x3d_session_get_field(session, font, "justify", &stored) == X3D_OK);
  REQUIRE(x3d_field_value_view(stored, &view) == X3D_OK);
  REQUIRE(view.count == 2);
  token = static_cast<const x3d_string *>(view.data);
  CHECK(std::string(token[0].data, token[0].size) == "MIDDLE");
  CHECK(std::string(token[1].data, token[1].size) == "BEGIN");
  x3d_field_value_free(stored);

  // A TextureBackground face authored as a ComposedCubeMapTexture.
  x3d_delta *delta = nullptr;
  REQUIRE(x3d_session_snapshot(session, X3D_VIEW_NONE, &delta) == X3D_OK);
  x3d_delta_free(delta);
  x3d_environment *env = nullptr;
  REQUIRE(x3d_session_environment(session, &env) == X3D_OK);
  x3d_texture_data face{};
  REQUIRE(x3d_environment_face(env, 0, &face, sizeof face) == X3D_OK);
  CHECK(face.source == X3D_TEXTURE_SOURCE_CUBE);
  CHECK(face.stage_count == 6);
  CHECK(x3d_environment_face(env, 1, &face, sizeof face) == X3D_ERR_NOT_FOUND);
  x3d_environment_free(env);
  REQUIRE(x3d_session_destroy(session) == X3D_OK);
}

TEST_CASE("C API reaches an IS-connected PROTO interface field") {
  const char xml[] = R"(<X3D profile='Full' version='4.0'><Scene>
    <ProtoDeclare name='Ball'><ProtoInterface>
    <field accessType='inputOutput' type='SFColor' name='col' value='1 0 0'/>
    <field accessType='inputOutput' type='SFFloat' name='extra' value='5'/></ProtoInterface>
    <ProtoBody><Transform><Shape><Appearance><Material DEF='M'><IS><connect nodeField='diffuseColor' protoField='col'/></IS></Material></Appearance><Sphere/></Shape></Transform></ProtoBody></ProtoDeclare>
    <ProtoInstance DEF='P' name='Ball'><fieldValue name='col' value='0 1 0'/></ProtoInstance></Scene></X3D>)";
  x3d_doc *doc = nullptr;
  x3d_session *session = nullptr;
  REQUIRE(x3d_test_load(xml, sizeof xml - 1, X3D_ENCODING_XML, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  REQUIRE(x3d_session_create(&doc, nullptr, &session) == X3D_OK);
  const x3d_node *p = nullptr;
  REQUIRE(x3d_session_find_def(session, "P", &p) == X3D_OK);
  x3d_field_desc desc{};
  REQUIRE(x3d_session_find_field(session, p, "col", &desc, sizeof desc) == X3D_OK);
  CHECK(std::string(desc.name) == "col");
  CHECK(desc.type == X3D_SFCOLOR);
  CHECK(desc.access == X3D_ACCESS_INPUT_OUTPUT);
  REQUIRE(x3d_session_find_field(session, p, "extra", &desc, sizeof desc) == X3D_OK);
  CHECK(desc.type == X3D_SFFLOAT);

  struct Heard { int calls = 0; std::string field; float green = -1; } heard;
  x3d_listener_id id = 0;
  REQUIRE(x3d_session_add_field_listener(
              session, p, "col",
              [](void *user, const x3d_node *, const char *field, const x3d_value *value) {
                auto &h = *static_cast<Heard *>(user);
                ++h.calls;
                h.field = field;
                h.green = static_cast<const float *>(value->data)[1];
              },
              &heard, &id) == X3D_OK);

  x3d_field_value *read = nullptr;
  REQUIRE(x3d_session_get_field(session, p, "col", &read) == X3D_OK);
  x3d_value view{};
  REQUIRE(x3d_field_value_view(read, &view) == X3D_OK);
  CHECK(static_cast<const float *>(view.data)[1] == 1.0f);
  x3d_field_value_free(read);

  float blue[3] = {0, 0.5f, 1};
  const x3d_value value{X3D_SFCOLOR, 1, blue};
  CHECK(x3d_session_set_field(session, p, "col", &value) == X3D_OK);
  CHECK(x3d_session_post_event(session, p, "set_col", &value) == X3D_OK);
  REQUIRE(x3d_session_tick(session, 0.0) == X3D_OK);
  CHECK(heard.calls >= 1);
  CHECK(heard.field == "col");
  CHECK(heard.green == 0.5f);
  REQUIRE(x3d_session_get_field(session, p, "col", &read) == X3D_OK);
  REQUIRE(x3d_field_value_view(read, &view) == X3D_OK);
  CHECK(static_cast<const float *>(view.data)[2] == 1.0f);
  x3d_field_value_free(read);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}

TEST_SUITE_END();

TEST_CASE("C API DIS nodes use the network the host lets them") {
  const std::string xml = "<X3D version='4.1' profile='Full'><Scene>"
      "<EspduTransform DEF='Out' networkMode='networkWriter' address='127.0.0.1' port='47117' "
      "siteID='1' applicationID='2' entityID='3' marking='tank' writeInterval='0.01'/>"
      "<EspduTransform DEF='In' networkMode='networkReader' address='127.0.0.1' port='47117' "
      "siteID='1' applicationID='2' entityID='3' readInterval='0.01'/></Scene></X3D>";
  struct Host {
    int asked = 0, allow = 0;
    std::string address;
  } host;
  x3d_session_options options{};
  options.struct_size = sizeof options;
  options.dis_user = &host;
  options.dis_handler = [](void *user, const x3d_dis_request *request, size_t size) -> int {
    auto &h = *static_cast<Host *>(user);
    ++h.asked;
    if (size != sizeof *request || *request->relay_address) return 0;
    h.address = request->address + (":" + std::to_string(request->port));
    return h.allow;
  };
  x3d_doc *doc = nullptr;
  REQUIRE(x3d_test_load(xml.data(), xml.size(), X3D_ENCODING_AUTO, nullptr, nullptr, nullptr, &doc) == X3D_OK);
  x3d_session *session = nullptr;
  x3d_build_info info{};
  REQUIRE(x3d_get_build_info(&info, sizeof info) == X3D_OK);
  if (!(info.features & X3D_FEATURE_DIS)) {
    CHECK(x3d_session_create(&doc, &options, &session) == X3D_ERR_UNSUPPORTED);
    CHECK(doc != nullptr);
    x3d_doc_free(doc);
    return;
  }
  REQUIRE(x3d_session_create(&doc, &options, &session) == X3D_OK);
  const x3d_node *in = nullptr;
  REQUIRE(x3d_session_find_def(session, "In", &in) == X3D_OK);
  double now = 0;
  const auto heard = [&](int ticks) {
    for (int i = 0; i < ticks; ++i) {
      REQUIRE(x3d_session_tick(session, now += 0.1) == X3D_OK);
      x3d_field_value *field = nullptr;
      REQUIRE(x3d_session_get_field(session, in, "marking", &field) == X3D_OK);
      x3d_value view{};
      REQUIRE(x3d_field_value_view(field, &view) == X3D_OK);
      const auto *text = static_cast<const x3d_string *>(view.data);
      const bool same = std::string(text->data, text->size) == "tank";
      x3d_field_value_free(field);
      if (same) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return false;
  };
  CHECK_FALSE(heard(5));
  CHECK(host.asked == 2);
  CHECK(host.address == "127.0.0.1:47117");
  host.allow = 1;
  CHECK_FALSE(heard(5));
  CHECK(host.asked == 2);
  REQUIRE(x3d_session_dis_reopen(session) == X3D_OK);
  CHECK(heard(100));
  CHECK(host.asked == 3);
  CHECK(x3d_session_destroy(session) == X3D_OK);
}
