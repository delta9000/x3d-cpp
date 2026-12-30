// X3DRC server over the loopback transport: handshake, addressing, admission,
// preflight, the tick gate, reads, events, back-pressure and faults.
#include "harness.hpp"
#include "x3drc/transport.hpp"

#include <doctest/doctest.h>

#include <x3d/nodes/PointLight.hpp>
#include <x3d/nodes/Transform.hpp>

#include "socket.hpp" // last: Windows headers define macros that X3D names collide with

#include <chrono>
#include <algorithm>
#include <future>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

using namespace x3drc_test;
namespace rc = x3d::x3drc;
namespace net = x3d::x3drc::net;

namespace {

std::string submitOne(const std::string &at, const std::string &value, const std::string &op = "set") {
  return R"({"ops":[{"op":")" + op + R"(","at":")" + at + R"(","value":)" + value + "}]}";
}

/// The state of every update.status for `submission`, in order.
std::vector<std::string> states(Client &c, const std::string &submission) {
  std::vector<std::string> out;
  for (auto &m : c.take("update.status"))
    if (str(params(m), "submission") == submission) out.push_back(str(params(m), "state"));
  return out;
}

x3d::nodes::X3DNode *node(Harness &h, const char *def) { return h.rt->scene().resolve(def).get(); }

} // namespace

TEST_CASE("x3drc handshake: hello first, version, token, role, batches") {
  Harness h;
  Client c(h);
  CHECK(errorCode(c.call("scene.query")) == -32002);
  CHECK(errorKind(c.call("scene.query")) == "not_initialized");

  auto v = c.call("session.hello", R"({"protocol":{"min":"0.3","max":"0.4"},"auth":{"token":"op"}})");
  CHECK(errorKind(v) == "version_mismatch");
  CHECK(error(v)->member("data")->member("supported")->array().size() == 2);

  auto batch = c.raw(R"([{"jsonrpc":"2.0","id":1,"method":"session.ping"}])");
  REQUIRE(batch.size() == 1);
  CHECK(errorCode(batch[0]) == -32600);
  auto junk = c.raw("{nope");
  REQUIRE(junk.size() == 1);
  CHECK(errorCode(junk[0]) == -32700);

  auto ok = c.hello("op");
  REQUIRE(result(ok));
  CHECK(str(result(ok), "protocol") == "0.1");
  CHECK(str(result(ok), "role") == "operator");
  CHECK(result(ok)->member("granted")->array().size() == 3);
  CHECK(str(result(ok)->member("x3d"), "profile") == "Immersive");
  // A client that reconnects to another server can tell.
  const auto world = str(result(ok)->member("clock"), "world");
  CHECK(world.size() == 18);
  Harness other;
  Client there(other);
  auto newer = there.call("session.hello", R"({"protocol":{"min":"0.1","max":"0.7"},"auth":{"token":"op"}})");
  CHECK(str(result(newer), "protocol") == "0.2");
  CHECK(str(result(newer)->member("clock"), "world") != world);
  CHECK(num(result(ok)->member("limits"), "maxOps") == 1024);
  CHECK(errorCode(c.hello("op")) == -32600);

  Client observer(h);
  auto o = observer.hello("obs", R"(,"want":["scene.read","update.submit"])");
  CHECK(str(result(o), "role") == "observer");
  REQUIRE(result(o)->member("granted")->array().size() == 1);
  CHECK(result(o)->member("granted")->array()[0].str() == "scene.read");

  Client bad(h);
  CHECK(errorKind(bad.hello("wrong")) == "auth_failed");
  int code = 0;
  std::string reason;
  CHECK(bad.ch->closeRequested(code, reason));
  CHECK(code == 4003);
}

TEST_CASE("x3drc envelope: an id that is not a string or number is answered with null") {
  Harness h;
  Client c(h);
  for (const char *id : {"{}", "[1]", "true"}) {
    auto out = c.raw(std::string(R"({"jsonrpc":"2.0","id":)") + id + R"(,"method":"session.ping"})");
    REQUIRE(out.size() == 1);
    CHECK(errorCode(out[0]) == -32600);
    CHECK(out[0]->member("id")->isNull());
  }
}

TEST_CASE("x3drc handshake: pre-hello limits and timeout") {
  rc::Limits l;
  l.preHelloBytes = 100;
  l.helloTimeout = std::chrono::milliseconds(0);
  Harness h(l);
  Client big(h);
  big.raw(R"({"jsonrpc":"2.0","method":"x","params":{"pad":")" + std::string(200, 'a') + "\"}}");
  int code = 0;
  std::string reason;
  CHECK(big.ch->closeRequested(code, reason));
  CHECK(code == 4001);
  Client slow(h);
  h.server->service();
  CHECK(slow.ch->closeRequested(code, reason));
  CHECK(code == 4001);
}

TEST_CASE("x3drc inbound queue: a peer that outruns service() is closed with 4008") {
  rc::Limits l;
  l.maxInboundBytes = 1000;
  Harness h(l);
  Client fast(h), calm(h);
  const std::string ping = R"({"jsonrpc":"2.0","id":1,"method":"session.ping"})";
  for (int i = 0; i < 100; ++i) fast.ch->receive(ping); // nothing services in between
  calm.ch->receive(ping);
  h.server->service();
  int code = 0;
  std::string reason;
  CHECK(fast.ch->closeRequested(code, reason));
  CHECK(code == 4008);
  CHECK_FALSE(calm.ch->closeRequested(code, reason));
  // Serviced queues start empty again: the same traffic in small bursts is fine.
  Client steady(h);
  for (int i = 0; i < 100; ++i) {
    steady.ch->receive(ping);
    h.server->service();
  }
  CHECK_FALSE(steady.ch->closeRequested(code, reason));
}

TEST_CASE("x3drc service: a peer that floods requests takes turns with the others") {
  rc::Limits l;
  l.serviceBudget = std::chrono::milliseconds(0); // one message per session and call
  Harness h(l);
  Client flood(h), calm(h);
  flood.hello("obs");
  calm.hello("obs");
  const std::string ping = R"({"jsonrpc":"2.0","id":1,"method":"session.ping"})";
  for (int i = 0; i < 50; ++i) flood.ch->receive(ping);
  const auto answered = [](Client &c) {
    c.drain();
    const auto n = c.inbox.size();
    c.inbox.clear();
    return n;
  };
  CHECK(result(calm.call("session.ping")));
  CHECK(answered(flood) == 1);
  // The rest waits, and waitForWork does not sleep on it.
  const auto limit = std::chrono::steady_clock::now() + std::chrono::seconds(60);
  std::size_t later = 0;
  for (int i = 0; i < 49; ++i) {
    h.server->waitForWork(limit);
    h.server->service();
    later += answered(flood);
  }
  CHECK(later == 49);
  CHECK(std::chrono::steady_clock::now() < limit);
}

TEST_CASE("x3drc service: messages a departed peer left behind") {
  rc::Limits l;
  l.serviceBudget = std::chrono::milliseconds(0);
  Harness h(l);
  rc::ChannelInfo web;
  web.kind = rc::ChannelInfo::Kind::WebSocket;
  Client gone(h, web);
  gone.hello("obs");
  rc::ChannelInfo piped;
  piped.kind = rc::ChannelInfo::Kind::Stdio;
  Client stdio(h, piped);
  stdio.hello("obs");
  for (Client *c : {&gone, &stdio}) {
    for (int i = 0; i < 5; ++i) c->ch->receive(R"({"jsonrpc":"2.0","id":1,"method":"session.ping"})");
    c->ch->closedByPeer();
  }
  // A WebSocket peer's slot is free at once; piped input is answered to its end.
  h.server->service();
  CHECK(h.server->sessionCount() == 1);
  for (int i = 0; i < 4; ++i) h.server->service();
  CHECK(h.server->sessionCount() == 0);
  stdio.drain();
  CHECK(stdio.inbox.size() == 5);
}

TEST_CASE("x3drc sessions: connections that never log in give way to new ones") {
  rc::Limits l;
  l.maxSessions = 2;
  Harness h(l);
  Client idle1(h), idle2(h);
  Client one(h);
  int code = 0;
  std::string reason;
  CHECK(idle1.ch->closeRequested(code, reason)); // the oldest goes first
  CHECK(code == 4001);
  CHECK_FALSE(idle2.ch->closeRequested(code, reason));
  CHECK(result(one.hello("obs")));
  CHECK(h.server->sessionCount() == 2);
  Client two(h);
  CHECK(idle2.ch->closeRequested(code, reason));
  CHECK(result(two.hello("obs")));
  // Sessions that logged in keep their slots.
  CHECK(h.server->open({}) == nullptr);
  CHECK(h.server->sessionCount() == 2);
  one.ch->closedByPeer();
  h.server->service();
  CHECK(h.server->sessionCount() == 1);
  // So does a connection whose transport already established a role.
  rc::ChannelInfo known;
  known.preauthorized = rc::Role::Observer;
  auto early = h.server->open(known);
  REQUIRE(early);
  CHECK(h.server->open({}) == nullptr);
  CHECK_FALSE(early->closeRequested(code, reason));
}

TEST_CASE("x3drc audit: long client names are cut and refused logins are logged") {
  std::vector<std::string> lines;
  Harness h({}, kScene, kPolicy, [&](const std::string &line) { lines.push_back(line); });
  Client c(h);
  REQUIRE(result(c.hello("op", R"(,"client":{"name":")" + std::string(5000, 'n') + "\"}")));
  REQUIRE(lines.size() == 1);
  CHECK(lines[0].size() < 300);
  lines.clear();
  for (int i = 0; i < 100; ++i) h.server->refusedLogin("ws:192.0.2.1");
  h.server->service();
  REQUIRE(lines.size() == 65);
  CHECK(lines[0] == "auth_failed peer=\"ws:192.0.2.1\"");
  CHECK(lines[64] == "auth_failed more=36");
}

TEST_CASE("x3drc stdio and bearer sessions take their preauthorized role") {
  Harness h;
  rc::ChannelInfo info;
  info.kind = rc::ChannelInfo::Kind::Stdio;
  info.preauthorized = rc::Role::Admin;
  Client c(h, info);
  CHECK(str(result(c.call("session.hello", R"({"protocol":{"min":"0.1","max":"0.1"}})")), "role") == "admin");
}

namespace {

/// A blocking pipe, as a host's stdin and stdout usually are.
struct TestPipe {
  int fds[2] = {-1, -1};
#ifdef _WIN32
  TestPipe() { REQUIRE(::_pipe(fds, 4096, _O_BINARY | _O_NOINHERIT) == 0); }
  static auto write(int fd, const char *data, std::size_t n) { return ::_write(fd, data, static_cast<unsigned>(n)); }
  static auto read(int fd, char *data, std::size_t n) { return ::_read(fd, data, static_cast<unsigned>(n)); }
  static void closeEnd(int fd) { ::_close(fd); }
  static bool pending(int fd) {
    DWORD n = 0;
    return !::PeekNamedPipe(reinterpret_cast<HANDLE>(::_get_osfhandle(fd)), nullptr, 0, nullptr, &n, nullptr) || n > 0;
  }
#else
  TestPipe() { REQUIRE(::pipe(fds) == 0); }
  static auto write(int fd, const char *data, std::size_t n) { return ::write(fd, data, n); }
  static auto read(int fd, char *data, std::size_t n) { return ::read(fd, data, n); }
  static void closeEnd(int fd) { ::close(fd); }
  static bool pending(int fd) {
    pollfd p{fd, POLLIN, 0};
    return ::poll(&p, 1, 0) > 0;
  }
#endif
  ~TestPipe() {
    for (int fd : fds)
      if (fd >= 0) closeEnd(fd);
  }
  /// Write until the pipe is full.
  void fill() {
#ifdef _WIN32
    const std::string block(4096, 'x'); // the size of the pipe
    REQUIRE(write(fds[1], block.data(), block.size()) == static_cast<int>(block.size()));
#else
    const int flags = ::fcntl(fds[1], F_GETFL);
    REQUIRE(::fcntl(fds[1], F_SETFL, flags | O_NONBLOCK) == 0);
    const std::string block(4096, 'x');
    while (::write(fds[1], block.data(), block.size()) > 0) {
    }
    REQUIRE(::fcntl(fds[1], F_SETFL, flags) == 0);
#endif
  }
};

} // namespace

TEST_CASE("x3drc stdio: a line comes in and its answer goes out") {
  Harness h;
  TestPipe in, out;
  rc::StdioTransport transport(*h.server, rc::Role::Operator, in.fds[0], out.fds[1]);
  const std::string hello =
      R"({"jsonrpc":"2.0","id":1,"method":"session.hello","params":{"protocol":{"min":"0.1","max":"0.1"}}})" "\r\n";
  REQUIRE(TestPipe::write(in.fds[1], hello.data(), hello.size()) == static_cast<int>(hello.size()));
  REQUIRE(waitUntil([&] {
    h.server->service();
    return TestPipe::pending(out.fds[0]);
  }));
  std::string answer;
  char c = 0;
  while (c != '\n' && TestPipe::read(out.fds[0], &c, 1) == 1) answer += c;
  CHECK(answer.find(R"("role":"operator")") != std::string::npos);
  CHECK_FALSE(transport.finished());
  // The end of the input ends the session.
  TestPipe::closeEnd(std::exchange(in.fds[1], -1));
  CHECK(waitUntil([&] {
    h.server->service();
    return transport.finished();
  }));
}

TEST_CASE("x3drc stdio: a peer that stops reading a blocking stdout does not hang shutdown") {
  bool greeted = false;
  Harness h({}, kScene, kPolicy, [&](const std::string &line) {
    if (line.starts_with("hello ")) greeted = true;
  });
  TestPipe in, out;
  out.fill();
  auto transport = std::make_unique<rc::StdioTransport>(*h.server, rc::Role::Operator, in.fds[0], out.fds[1]);
  const std::string hello =
      R"({"jsonrpc":"2.0","id":1,"method":"session.hello","params":{"protocol":{"min":"0.1","max":"0.1"}}})" "\n";
  REQUIRE(TestPipe::write(in.fds[1], hello.data(), hello.size()) == static_cast<int>(hello.size()));
  // The hello audit entry confirms service() handled the request.
  REQUIRE(waitUntil([&] {
    h.server->service();
    return greeted;
  }));
  auto closing = std::async(std::launch::async, [&] { transport.reset(); });
  const bool finished = closing.wait_for(std::chrono::seconds(30)) == std::future_status::ready;
  if (!finished) {
    // Unblock the writer so the test can end, then fail.
    std::vector<char> sink(1 << 16);
    while (closing.wait_for(std::chrono::milliseconds(10)) != std::future_status::ready)
      if (TestPipe::pending(out.fds[0])) (void)!TestPipe::read(out.fds[0], sink.data(), sink.size());
  }
  CHECK(finished);
}

TEST_CASE("x3drc addressing: handles per session, guesses, hostile names, aliases") {
  Harness h;
  Client a(h), b(h);
  a.hello("op");
  b.hello("op");
  auto q = a.call("scene.query", R"({"name":"Lamp"})");
  REQUIRE(result(q)->member("nodes")->array().size() == 1);
  const std::string handle = str(&result(q)->member("nodes")->array()[0], "h");
  CHECK(str(&result(q)->member("nodes")->array()[0], "path") == "Lamp");
  CHECK(str(&result(q)->member("nodes")->array()[0], "type") == "PointLight");

  auto read = a.call("scene.read", R"({"fields":["$)" + handle + R"(#intensity"]})");
  CHECK(num(&result(read)->member("fields")->array()[0], "value") == doctest::Approx(0.5));
  // b never received that handle, and nobody the other: neither names a node.
  auto guessed = b.call("scene.read", R"({"fields":["$)" + handle + R"(#intensity","$n-999#on"]})");
  const auto &kinds = result(guessed)->member("fields")->array();
  CHECK(str(kinds[0].member("error")->member("data"), "kind") == "stale_handle");
  CHECK(str(kinds[1].member("error")->member("data"), "kind") == "not_found");

  for (const char *name : {"A%3A%3AB", "%24x", "a%2541"}) {
    auto r = a.call("scene.query", std::string(R"({"name":")") + name + "\"}");
    REQUIRE(result(r)->member("nodes")->array().size() == 1);
    CHECK(str(&result(r)->member("nodes")->array()[0], "path") == name);
  }

  // set_translation and translation are one target: the first op is superseded.
  auto s = a.call("update.submit", R"({"ops":[{"op":"set","at":"Marker#set_translation","value":[1,0,0]},
                                              {"op":"set","at":"Marker#translation_changed","value":[2,0,0]}]})");
  const std::string id = str(result(s), "submission");
  h.tick();
  auto st = a.take("update.status");
  REQUIRE(st.size() == 2);
  const auto &ops = params(st[1])->member("ops")->array();
  REQUIRE(ops.size() == 2);
  CHECK(ops[0].str() == "superseded");
  CHECK(ops[1].str() == "applied");
  CHECK(dynamic_cast<x3d::nodes::Transform *>(node(h, "Marker"))->getTranslation().x == 2);

  // A deleted node's handle is stale.
  auto qm = a.call("scene.query", R"({"name":"Child"})");
  CHECK(result(qm)->member("nodes")->array().empty()); // not exposed to an operator
  Client ed(h);
  ed.hello("ed");
  auto qc = ed.call("scene.query", R"({"name":"Child"})");
  const std::string child = str(&result(qc)->member("nodes")->array()[0], "h");
  h.rt->context().detachNodes({node(h, "Child")});
  auto stale = ed.call("scene.describe", R"({"at":"$)" + child + "\"}");
  CHECK(errorKind(stale) == "stale_handle");
}

TEST_CASE("x3drc admission: one bad op rejects the whole submission") {
  Harness h;
  Client c(h);
  c.hello("op");
  auto bad = c.call("update.submit", R"({"ops":[{"op":"set","at":"Lamp#intensity","value":0.2},
                                              {"op":"set","at":"Lamp#intensity","value":1.4}]})");
  CHECK(errorKind(bad) == "invalid_value");
  CHECK(num(error(bad)->member("data"), "op") == 1);
  CHECK(error(bad)->member("data")->member("range")->array().size() == 2);
  h.tick();
  CHECK(c.take("update.status").empty());
  CHECK(dynamic_cast<x3d::nodes::PointLight *>(node(h, "Lamp"))->getIntensity() == 0.5f);

  auto unknownMember = c.call("update.submit", R"({"ops":[{"op":"set","at":"Lamp#intensity","value":0.2,"mode":"x"}]})");
  CHECK(errorCode(unknownMember) == -32602);
  CHECK(errorCode(c.call("update.submit", R"({"ops":[],"extra":1})")) == -32602);

  auto clearThenSet = c.call("update.submit", R"({"ops":[{"op":"clear","at":"Path#keyValue"},
                                                       {"op":"setIndex","at":"Path#keyValue","index":0,"value":2}]})");
  CHECK(errorKind(clearThenSet) == "index_out_of_range");
  CHECK(num(error(clearThenSet)->member("data"), "op") == 1);

  CHECK(errorKind(c.call("update.submit", submitOne("Lamp#intensity", "\"x\""))) == "invalid_value");
  CHECK(errorKind(c.call("update.submit", submitOne("F#fogType", "\"FOGGY\""))) == "invalid_value");
  CHECK(errorKind(c.call("update.submit", submitOne("Lamp#location", "[0,0,0]"))) == "denied");
  CHECK(errorKind(c.call("update.submit", submitOne("Secret#diffuseColor", "[1,0,0]"))) == "not_found");
  CHECK(errorKind(c.call("update.submit", submitOne("Nope#on", "true"))) == "not_found");
  CHECK(errorKind(c.call("update.submit", submitOne("Sh#appearance", "null"))) == "access");
  CHECK(errorKind(c.call("update.submit", submitOne("Lamp#intensity", "1", "append"))) == "type_mismatch");
  // The specification's own ranges apply below the policy's.
  Client adm(h);
  adm.hello("adm");
  CHECK(errorKind(adm.call("update.submit", submitOne("Secret#transparency", "2"))) == "invalid_value");
  CHECK(result(adm.call("update.submit", submitOne("Secret#transparency", "0.5"))));
}

TEST_CASE("x3drc security: the denylist below admin") {
  Harness h;
  Client op(h), adm(h);
  op.hello("op");
  adm.hello("adm");
  auto url = op.call("update.submit", submitOne("Link#url", R"(["evil.x3d"])"));
  CHECK(errorKind(url) == "denied");
  CHECK(error(url)->member("message")->str() == "Anchor.url needs the admin role");
  CHECK(errorKind(op.call("update.submit", submitOne("Dis#address", "\"10.0.0.1\""))) == "denied");
  CHECK(result(op.call("update.submit", submitOne("Dis#translation", "[1,2,3]"))));
  CHECK(result(adm.call("update.submit", submitOne("Link#url", R"(["ok.x3d"])"))));
  Client obs(h);
  obs.hello("obs");
  CHECK(errorKind(obs.call("update.submit", submitOne("Lamp#intensity", "0.3"))) == "denied");
  auto described = op.call("scene.describe", R"({"at":"Link"})");
  for (const auto &f : result(described)->member("fields")->array())
    if (f.member("name")->str() == "url") CHECK_FALSE(f.member("writable")->boolean);
}

TEST_CASE("x3drc security: url families, url loads and ProgramShader are denied below admin") {
  const char *scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <Background DEF='Sky'/>
    <Inline DEF='In' load='false'/>
    <Shape><Appearance><ProgramShader DEF='Prog' language='Cg'/></Appearance></Shape>
    <Transform DEF='Plain'/>
  </Scene></X3D>)";
  Harness h({}, scene, R"({"tokens": {"ed": "editor", "adm": "admin"}})");
  Client ed(h), adm(h);
  ed.hello("ed");
  adm.hello("adm");
  for (const char *at : {"Sky#frontUrl", "Sky#bottomUrl", "Sky#backUrl"})
    CHECK_MESSAGE(errorKind(ed.call("update.submit", submitOne(at, R"(["x.png"])"))) == "denied", at);
  CHECK(errorKind(ed.call("update.submit", submitOne("In#load", "true"))) == "denied");
  CHECK(errorKind(ed.call("update.submit", submitOne("Prog#language", "\"GLSL\""))) == "denied");
  CHECK(result(ed.call("update.submit", submitOne("Plain#translation", "[1,2,3]"))));
  CHECK(result(adm.call("update.submit", submitOne("Sky#frontUrl", R"(["x.png"])"))));
  CHECK(result(adm.call("update.submit", submitOne("In#load", "true"))));
}

TEST_CASE("x3drc security: an editor cannot reach a denied field through ROUTEs") {
  const char *scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <Group><MetadataString DEF='Meta' containerField='metadata'/></Group>
    <Shape><Appearance><ImageTexture DEF='Tex' url='"a.png"'/></Appearance></Shape>
    <TimeSensor DEF='Clock'/>
    <BooleanSequencer DEF='Switch' key='0' keyValue='false'/>
    <IntegerSequencer DEF='Count' key='0' keyValue='1'/>
    <BooleanToggle DEF='Toggle'/><BooleanFilter DEF='Filter'/>
    <Inline DEF='In' load='false'/>
    <MicrophoneSource DEF='Mic' enabled='false'/>
    <EspduTransform DEF='Dis'/>
    <Script DEF='Sc' url='"javascript:"'><field name='in' type='SFFloat' accessType='inputOnly'/>
      <field name='out' type='MFString' accessType='outputOnly'/></Script>
    <PointLight DEF='Lamp'/><Transform DEF='Free'/>
    <ROUTE fromNode='Meta' fromField='value' toNode='Tex' toField='url'/>
    <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Switch' toField='set_fraction'/>
    <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Count' toField='set_fraction'/>
    <ROUTE fromNode='Switch' fromField='value_changed' toNode='Mic' toField='enabled'/>
    <ROUTE fromNode='Count' fromField='value_changed' toNode='Dis' toField='port'/>
    <ROUTE fromNode='Lamp' fromField='on' toNode='Toggle' toField='set_boolean'/>
    <ROUTE fromNode='Toggle' fromField='toggle' toNode='Filter' toField='set_boolean'/>
    <ROUTE fromNode='Filter' fromField='inputTrue' toNode='In' toField='load'/>
    <ROUTE fromNode='Lamp' fromField='intensity' toNode='Sc' toField='in'/>
    <ROUTE fromNode='Sc' fromField='out' toNode='Tex' toField='url'/>
  </Scene></X3D>)";
  Harness h({}, scene, R"({"tokens": {"ed": "editor", "adm": "admin", "op": "operator"},
    "expose": [{"at": "Count", "fields": ["keyValue"]}]})");
  Client ed(h), adm(h), op(h);
  ed.hello("ed");
  adm.hello("adm");
  op.hello("op");
  const auto write = [](Client &c, const char *at, const char *value) {
    return c.call("update.submit", submitOne(at, value));
  };
  const auto refused = write(ed, "Meta#value", R"(["evil.png"])");
  CHECK(errorKind(refused) == "denied");
  CHECK(error(refused)->member("message")->str() ==
        "MetadataString.value needs the admin role: a ROUTE leads from it to ImageTexture.url");
  CHECK(errorKind(write(ed, "Switch#keyValue", "[true]")) == "denied");
  CHECK(errorKind(write(ed, "Lamp#on", "false")) == "denied"); // toggle, filter, Inline.load
  CHECK(errorKind(write(ed, "Mic#gain", "1")) == "denied");
  // What a Script does with its input is its author's choice.
  CHECK(result(write(ed, "Lamp#intensity", "0.2")));
  CHECK(result(write(ed, "Free#translation", "[1,2,3]")));
  // A field the policy exposes brings its authored behaviour, to every role.
  CHECK(result(write(ed, "Count#keyValue", "[4]")));
  CHECK(result(write(op, "Count#keyValue", "[5]")));
  CHECK(result(write(adm, "Meta#value", R"(["b.png"])")));
  const auto described = ed.call("scene.describe", R"({"at":"Meta"})");
  for (const auto &f : result(described)->member("fields")->array())
    if (f.member("name")->str() == "value") CHECK_FALSE(f.member("writable")->boolean);
}

TEST_CASE("x3drc security: a ROUTE added after admission is checked at the tick") {
  const char *scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <Group><MetadataString DEF='Meta' containerField='metadata'/></Group>
    <Shape><Appearance><ImageTexture DEF='Tex' url='"a.png"'/></Appearance></Shape></Scene></X3D>)";
  Harness h({}, scene, R"({"tokens": {"ed": "editor"}})");
  Client ed(h);
  ed.hello("ed");
  CHECK(result(ed.call("update.submit", submitOne("Meta#value", R"(["evil.png"])"))));
  auto &defs = h.rt->scene().defs;
  h.rt->addRoute(defs.at("Meta").get(), "value", defs.at("Tex").get(), "url");
  h.tick();
  const auto statuses = ed.take("update.status");
  REQUIRE(statuses.size() == 2);
  CHECK(str(params(statuses[1]), "state") == "failed");
  CHECK(str(params(statuses[1]), "effects") == "none");
}

TEST_CASE("x3drc policy: a root path rule stays with its node") {
  const char *scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform DEF='A'/><Transform DEF='B'/></Scene></X3D>)";
  Harness h({}, scene, R"({"tokens": {"op": "operator"},
    "expose": [{"at": "/roots/1", "fields": ["translation"]}]})");
  Client op(h);
  op.hello("op");
  const auto write = [&](const char *at) {
    return op.call("update.submit", submitOne(at, "[1,2,3]"));
  };
  CHECK(result(write("B#translation")));
  h.rt->insertNode(nullptr, "", 0, h.rt->createNodes("<Group/>").front());
  h.tick();
  CHECK(result(write("B#translation")));
  CHECK(errorKind(write("A#translation")) == "not_found");
  // Whatever stands at the position once the node is gone is not exposed.
  h.rt->removeNode(nullptr, "", 2);
  h.rt->removeNode(nullptr, "", 0);
  h.rt->insertNode(nullptr, "", 1, h.rt->createNodes("<Transform/>").front());
  h.tick();
  CHECK(errorKind(write("/roots/1#translation")) == "not_found");
}

TEST_CASE("x3drc: an Inline handle read from children survives loading and URL replacement") {
  const char *scene = R"(<X3D profile='Full' version='4.0'><Scene>
    <Group DEF='Mount'><Inline DEF='Asset' load='false' url='"one"'/></Group>
    <Transform DEF='Copy' translation='5 0 0'><Inline USE='Asset'/></Transform>
    </Scene></X3D>)";
  x3d::sdk::SessionOptions options;
  options.inlineResolver = [](const auto &urls, const auto &) {
    std::string shapes = "<Shape><Box/></Shape>";
    if (urls.at(0) == "two") shapes += "<Shape><Sphere/></Shape>";
    auto doc = x3d::sdk::parseDocument("<X3D><Scene>" + shapes + "</Scene></X3D>");
    return std::make_shared<x3d::sdk::Scene>(std::move(doc.scene));
  };
  Harness h({}, scene, R"({"tokens":{"adm":"admin"}})", {}, options);
  Client c(h);
  REQUIRE(result(c.hello("adm")));
  auto q = result(c.call("scene.query", R"({"name":"Asset"})"));
  REQUIRE(q);
  REQUIRE(q->member("nodes")->array().size() == 1);
  const auto &nodes = q->member("nodes")->array();
  const auto &asset = nodes.front();
  CHECK(str(&asset, "type") == "Inline");
  const auto handle = str(&asset, "h");
  auto checkPlacements = [&] {
    auto read = result(c.call("scene.read", R"({"fields":["Mount#children","Copy#children"]})"));
    REQUIRE(read);
    const auto &fields = read->member("fields")->array();
    REQUIRE(fields.size() == 2);
    for (const auto &field : fields) {
      REQUIRE(field.member("value"));
      const auto &children = field.member("value")->array();
      REQUIRE(children.size() == 1);
      CHECK(str(&children.front(), "$ref") == handle);
    }
  };
  auto set = [&](const char *field, const char *value, size_t count) {
    REQUIRE(result(c.call("update.submit", submitOne("$" + handle + "#" + field, value))));
    h.tick();
    CHECK(h.rt->fullSnapshot().added.size() == count);
    checkPlacements();
  };
  checkPlacements();
  set("load", "true", 2);
  set("url", R"(["two"])", 4);
  set("load", "false", 0);
  set("load", "true", 4);
}

TEST_CASE("x3drc policy: every matching rule's range applies") {
  const char *policy = R"({
    "tokens": {"op": "operator"},
    "expose": [
      {"at": "Lamp", "fields": ["intensity"], "ranges": {"intensity": [0, 1]}},
      {"type": "PointLight", "fields": ["intensity"], "ranges": {"intensity": [0.25, 5]}}
    ]
  })";
  Harness h({}, kScene, policy);
  Client op(h);
  op.hello("op");
  CHECK(errorKind(op.call("update.submit", submitOne("Lamp#intensity", "0.1"))) == "invalid_value");
  CHECK(errorKind(op.call("update.submit", submitOne("Lamp#intensity", "2"))) == "invalid_value");
  CHECK(result(op.call("update.submit", submitOne("Lamp#intensity", "0.5"))));
  const auto described = op.call("scene.describe", R"({"at":"Lamp#intensity"})");
  const auto &range = result(described)->member("fields")->array()[0].member("range")->array();
  CHECK(range[0].number == 0.25);
  CHECK(range[1].number == 1);
}

TEST_CASE("x3drc policy: a rule naming no type, node or field is refused") {
  auto refused = [](const std::string &rule) {
    try {
      Harness h({}, kScene, (R"({"expose": [)" + rule + "]}").c_str());
    } catch (const std::invalid_argument &e) {
      return std::string(e.what());
    }
    return std::string();
  };
  CHECK(refused(R"({"at": "Lmap", "fields": ["intensity"]})").find("no such node") != std::string::npos);
  CHECK(refused(R"({"type": "pointlight", "fields": ["on"]})").find("no such node type") != std::string::npos);
  CHECK(refused(R"({"at": "Lamp", "fields": ["intensty"]})").find("no field intensty") != std::string::npos);
  CHECK(refused(R"({"type": "PointLight", "fields": ["on"], "ranges": {"intensty": [0, 1]}})")
            .find("no field intensty") != std::string::npos);
  CHECK(refused(R"({"at": "Lamp", "fields": ["set_intensity"]})").find("name the field intensity") !=
        std::string::npos);
  // Encoding attributes are not fields.
  CHECK(refused(R"({"at": "Lamp", "fields": ["DEF"]})").find("no field DEF") != std::string::npos);
  // Matching rules, and a node inside an Inline that may load later, are accepted.
  CHECK(refused(R"({"type": "Transform", "fields": ["*"]}, {"at": "Lamp", "fields": ["on"]})").empty());
  CHECK(refused(R"({"at": "In::Lamp", "fields": ["on"]})").empty());
}

TEST_CASE("x3drc describe: encoding attributes are not fields") {
  Harness h;
  Client ed(h);
  ed.hello("ed");
  auto d = ed.call("scene.describe", R"({"at":"Lamp"})");
  REQUIRE(result(d));
  for (const auto &f : result(d)->member("fields")->array())
    for (const char *attribute : {"DEF", "USE", "class", "id", "style", "IS"})
      CHECK(f.member("name")->str() != attribute);
  CHECK(errorKind(ed.call("scene.describe", R"({"at":"Lamp#class"})")) == "not_found");
  CHECK(errorKind(ed.call("update.submit", submitOne("Lamp#DEF", R"("Other")"))) == "not_found");
}

TEST_CASE("x3drc values: lone surrogates and invalid UTF-8 are invalid values") {
  Harness h;
  Client ed(h);
  ed.hello("ed");
  CHECK(errorKind(ed.call("update.submit", submitOne("Link#description", R"("ok\ud800")"))) ==
        "invalid_value");
  CHECK(errorKind(ed.call("update.submit", submitOne("Link#description", "\"ok\xED\xA0\x80\""))) ==
        "invalid_value");
  CHECK(errorKind(ed.call("update.submit", submitOne("Link#description", "\"\xC0\xAF\""))) ==
        "invalid_value");
  auto many = ed.call("update.submit", submitOne("Link#parameter", R"(["a","\udc00"])"));
  CHECK(errorKind(many) == "invalid_value");
  CHECK(str(error(many)->member("data"), "pointer").ends_with("/1"));
  CHECK(result(ed.call("update.submit", submitOne("Link#description", R"("caf\u00e9 \ud83d\ude00")"))));
}

TEST_CASE("x3drc read: reflected and authored aliases retain their wire values") {
  const char *scene = R"(<X3D profile='Immersive' version='3.3'><Scene>
    <PointLight DEF='Lamp' intensity='0.5'/>
    <Script DEF='Logic'>
      <field name='description' accessType='inputOutput' type='SFFloat' value='0.25'/>
    </Script>
  </Scene></X3D>)";
  Harness h({}, scene, R"({"tokens":{"ed":"editor"}})");
  Client ed(h);
  const auto hello = ed.hello("ed");
  REQUIRE(result(hello));

  ed.ch->receive(R"({"jsonrpc":"2.0","id":-0.0e+00,"method":"scene.read","params":{"fields":)"
                 R"(["Lamp#set_intensity","Logic#description","Logic#description_changed"]}})");
  h.server->service();
  std::string wire;
  REQUIRE(ed.ch->popOutgoing(wire));
  CHECK(wire == R"({"jsonrpc":"2.0","id":-0.0e+00,"result":{"world":")" + str(result(hello)->member("clock"), "world") +
                R"(","tick":0,"time":0,"fields":[{"value":0.5},{"value":0.25},{"value":0.25}]}})");
  CHECK_FALSE(ed.ch->popOutgoing(wire));
}

TEST_CASE("x3drc describe: exposed fields, ranges, labels and tokens") {
  Harness h;
  Client c(h);
  c.hello("op");
  auto d = c.call("scene.describe", R"({"at":"Lamp"})");
  REQUIRE(result(d));
  CHECK(str(result(d), "type") == "PointLight");
  const auto &fields = result(d)->member("fields")->array();
  CHECK(fields.size() == 3);
  bool sawIntensity = false;
  for (const auto &f : fields)
    if (f.member("name")->str() == "intensity") {
      sawIntensity = true;
      CHECK(f.member("type")->str() == "SFFloat");
      CHECK(f.member("access")->str() == "inputOutput");
      CHECK(f.member("writable")->boolean);
      CHECK(f.member("label")->str() == "Key light");
      CHECK(f.member("range")->array()[1].number == 1);
    }
  CHECK(sawIntensity);
  auto fog = c.call("scene.describe", R"({"at":"F#fogType"})");
  const auto *f0 = &result(fog)->member("fields")->array()[0];
  CHECK(f0->member("type")->str() == "SFString");
  CHECK(f0->member("tokens")->array().size() == 2);
}

TEST_CASE("x3drc submit: one per tick, FIFO across sessions, statuses in order") {
  Harness h;
  Client a(h), b(h);
  a.hello("op");
  b.hello("op");
  auto s1 = result(a.call("update.submit", submitOne("Lamp#intensity", "0.1")));
  auto s2 = result(b.call("update.submit", submitOne("Lamp#intensity", "0.2")));
  auto s3 = result(a.call("update.submit", submitOne("Lamp#intensity", "0.3")));
  CHECK(str(s1, "state") == "accepted");
  const auto *lamp = dynamic_cast<x3d::nodes::PointLight *>(node(h, "Lamp"));
  h.tick();
  CHECK(lamp->getIntensity() == 0.1f);
  CHECK(states(a, str(s1, "submission")) == std::vector<std::string>{"submitted", "processed"});
  h.tick();
  CHECK(lamp->getIntensity() == 0.2f);
  CHECK(states(b, str(s2, "submission")) == std::vector<std::string>{"submitted", "processed"});
  h.tick();
  CHECK(lamp->getIntensity() == 0.3f);
  CHECK(states(a, str(s3, "submission")) == std::vector<std::string>{"submitted", "processed"});
}

TEST_CASE("x3drc submit: composition and filtered outcomes") {
  Harness h;
  Client c(h);
  c.hello("op");
  h.rt->context().addInputFilter([](const x3d::runtime::FieldAddress &a, const std::any &) {
    return a.field != "on";
  });
  auto s = c.call("update.submit", R"({"ops":[
      {"op":"setIndex","at":"Path#keyValue","index":0,"value":5},
      {"op":"setIndex","at":"Path#keyValue","index":0,"value":6},
      {"op":"append","at":"Path#keyValue","value":7},
      {"op":"setIndex","at":"Path#keyValue","index":0,"value":8},
      {"op":"set","at":"Lamp#on","value":false}]})");
  REQUIRE(result(s));
  h.tick();
  auto st = c.take("update.status");
  REQUIRE(st.size() == 2);
  std::vector<std::string> ops;
  for (const auto &o : params(st[1])->member("ops")->array()) ops.push_back(std::string(o.str()));
  CHECK(ops == std::vector<std::string>{"superseded", "applied", "applied", "applied", "filtered"});
  auto r = c.call("scene.read", R"({"fields":["Path#keyValue","Lamp#on"]})");
  const auto &f = result(r)->member("fields")->array();
  REQUIRE(f[0].member("value")->array().size() == 3);
  CHECK(f[0].member("value")->array()[0].number == 8);
  CHECK(f[0].member("value")->array()[2].number == 7);
  CHECK(f[1].member("value")->boolean);
}

TEST_CASE("x3drc preflight: a node deleted after accept fails with no effects; later work runs") {
  Harness h;
  Client ed(h);
  ed.hello("ed");
  auto s1 = result(ed.call("update.submit", submitOne("Child#translation", "[1,1,1]")));
  auto s2 = result(ed.call("update.submit", submitOne("Marker#translation", "[3,0,0]")));
  auto s3 = result(ed.call("update.submit",
                           R"({"ops":[{"op":"setIndex","at":"Path#keyValue","index":9,"value":1}]})"));
  h.rt->context().detachNodes({node(h, "Child")});
  h.tick();
  auto st = ed.take("update.status");
  REQUIRE(st.size() == 2);
  CHECK(str(params(st[1]), "state") == "failed");
  CHECK(str(params(st[1]), "effects") == "none");
  CHECK(str(params(st[1])->member("error")->member("data"), "kind") == "stale_handle");
  h.tick();
  CHECK(states(ed, str(s2, "submission")).back() == "processed");
  h.tick();
  auto last = ed.take("update.status");
  REQUIRE(last.size() == 2);
  CHECK(str(params(last[1])->member("error")->member("data"), "kind") == "index_out_of_range");
  (void)s1;
  (void)s3;
}

TEST_CASE("x3drc submit: queue caps and cancellation on disconnect") {
  rc::Limits l;
  l.maxQueuedSubmits = 2;
  l.maxQueuedSubmitBytes = 1u << 20;
  Harness h(l);
  Client c(h), other(h);
  c.hello("op");
  other.hello("op");
  CHECK(result(c.call("update.submit", submitOne("Lamp#intensity", "0.1"))));
  CHECK(result(c.call("update.submit", submitOne("Lamp#intensity", "0.2"))));
  auto third = c.call("update.submit", submitOne("Lamp#intensity", "0.3"));
  CHECK(errorKind(third) == "resource_limit");
  CHECK(str(error(third)->member("data"), "limit") == "maxQueuedSubmits");
  auto last = result(other.call("update.submit", submitOne("Lamp#intensity", "0.9")));
  c.ch->closedByPeer();
  h.server->service();
  CHECK(h.server->sessionCount() == 1);
  h.tick();
  CHECK(dynamic_cast<x3d::nodes::PointLight *>(node(h, "Lamp"))->getIntensity() == 0.9f);
  CHECK(states(other, str(last, "submission")).back() == "processed");

  rc::Limits bytes;
  bytes.maxQueuedSubmitBytes = 200;
  Harness hb(bytes);
  Client cb(hb);
  cb.hello("op");
  auto big = cb.call("update.submit", R"({"ops":[{"op":"set","at":"Path#keyValue","value":[)" +
                                         std::string(300, '1') + "]}]}");
  CHECK(str(error(big)->member("data"), "limit") == "maxQueuedSubmitBytes");
}

TEST_CASE("x3drc session.close cancels queued work with a status") {
  Harness h;
  Client c(h);
  c.hello("op");
  auto s = result(c.call("update.submit", submitOne("Lamp#intensity", "0.1")));
  auto closed = c.call("session.close");
  CHECK(result(closed));
  CHECK(states(c, str(s, "submission")) == std::vector<std::string>{"cancelled"});
  int code = 0;
  std::string reason;
  CHECK(c.ch->closeRequested(code, reason));
  CHECK(code == 1000);
}

TEST_CASE("x3drc reads: one stamped boundary, per-field errors, hidden nodes, size") {
  rc::Limits l;
  l.maxMessageBytes = 4096;
  Harness h(l);
  Client c(h);
  const auto hello = c.hello("op");
  h.tick();
  auto r = c.call("scene.read", R"({"fields":["Lamp#intensity","Secret#transparency","Lamp#nope","Sh#appearance","Lamp#set_on"]})");
  const auto *res = result(r);
  CHECK(str(res, "world") == str(result(hello)->member("clock"), "world"));
  CHECK(num(res, "tick") == 1);
  const auto &f = res->member("fields")->array();
  CHECK(f[0].member("value"));
  CHECK(str(f[1].member("error")->member("data"), "kind") == "not_found");
  CHECK(str(f[2].member("error")->member("data"), "kind") == "not_found");
  // Sh is exposed, but its appearance is a node the operator cannot see.
  CHECK(str(f[3].member("error")->member("data"), "kind") == "denied");
  CHECK(f[4].member("value")->boolean);

  Client ed(h);
  ed.hello("ed");
  auto app = ed.call("scene.read", R"({"fields":["Sh#appearance"]})");
  CHECK(result(app)->member("fields")->array()[0].member("value")->member("$ref"));

  // The host stores a value larger than one message.
  std::vector<x3d::core::SFVec3f> points(400, x3d::core::SFVec3f{1.25f, 2.5f, 3.75f});
  CHECK(h.rt->context().writeField(node(h, "Big"), "point", std::any(points)) ==
        x3d::runtime::FieldWriteResult::Ok);
  h.tick();
  auto large = c.call("scene.read", R"({"fields":["Big#point"]})");
  CHECK(str(result(large)->member("fields")->array()[0].member("error")->member("data"), "kind") ==
        "resource_limit");
}

TEST_CASE("x3drc reads: the whole reply stays within one message") {
  rc::Limits l;
  l.maxMessageBytes = 4096;
  Harness h(l);
  Client c(h);
  c.hello("op");
  std::vector<x3d::core::SFVec3f> points(150, x3d::core::SFVec3f{1.25f, 2.5f, 3.75f});
  REQUIRE(h.rt->context().writeField(node(h, "Big"), "point", std::any(points)) ==
          x3d::runtime::FieldWriteResult::Ok);
  h.tick();
  const auto one = c.call("scene.read", R"({"fields":["Big#point"]})");
  CHECK(result(one)->member("fields")->array()[0].member("value"));
  const auto two = c.call("scene.read", R"({"fields":["Big#point","Big#point","Lamp#intensity"]})");
  REQUIRE(result(two));
  const auto &f = result(two)->member("fields")->array();
  REQUIRE(f.size() == 3);
  CHECK(f[0].member("value"));
  REQUIRE(f[1].member("error"));
  CHECK(str(f[1].member("error")->member("data"), "kind") == "resource_limit");
  CHECK(f[2].member("value"));
}

TEST_CASE("x3drc events: initial values stay within one message") {
  rc::Limits l;
  l.maxMessageBytes = 4096;
  Harness h(l);
  Client c(h);
  c.hello("op");
  std::vector<x3d::core::SFVec3f> points(100, x3d::core::SFVec3f{1.25f, 2.5f, 3.75f});
  REQUIRE(h.rt->context().writeField(node(h, "Big"), "point", std::any(points)) ==
          x3d::runtime::FieldWriteResult::Ok);
  const auto reply = c.call("events.subscribe", R"({"initial":true,"select":[{"at":"Big#point"},{"at":"Big#point"},)"
                                                R"({"at":"Big#point"},{"at":"Marker#translation"}]})");
  REQUIRE(result(reply));
  const auto &initial = result(reply)->member("initial")->array();
  REQUIRE(initial.size() == 4);
  CHECK(initial[0].member("value"));
  CHECK(initial[1].member("value"));
  REQUIRE(initial[2].member("error"));
  CHECK(str(initial[2].member("error")->member("data"), "limit") == "maxMessageBytes");
  CHECK(str(&initial[2], "at") == "Big#point");
  CHECK(initial[3].member("value")); // a small value still fits
}

TEST_CASE("x3drc events: every changes past one frame drop with an overflow notice") {
  rc::Limits l;
  l.softOutgoingBytes = 4096;
  Harness h(l);
  Client c(h);
  c.hello("op");
  std::string select;
  for (int i = 0; i < 20; ++i) select += std::string(i ? "," : "") + R"({"at":"Big#point"})";
  const auto sub = result(c.call("events.subscribe", R"({"policy":"every","select":[)" + select + "]}"));
  REQUIRE(sub);
  std::vector<x3d::core::SFVec3f> points(100, x3d::core::SFVec3f{1.25f, 2.5f, 3.75f});
  REQUIRE(h.rt->context().writeField(node(h, "Big"), "point", std::any(points)) ==
          x3d::runtime::FieldWriteResult::Ok);
  h.tick();
  const auto overflow = c.take("events.overflow");
  REQUIRE(overflow.size() == 1);
  CHECK(str(params(overflow[0]), "sub") == str(sub, "subscription"));
  const auto frames = c.take("events.frame");
  REQUIRE(frames.size() == 1);
  CHECK(params(frames[0])->member("changes")->array().size() == 2);
  // The next tick starts with an empty frame again.
  points.resize(10);
  REQUIRE(h.rt->context().writeField(node(h, "Big"), "point", std::any(points)) ==
          x3d::runtime::FieldWriteResult::Ok);
  h.tick();
  CHECK(c.take("events.overflow").empty());
  REQUIRE(c.take("events.frame").size() == 1);
}

TEST_CASE("x3drc events: initial values, latest, every, barriers") {
  Harness h;
  Client c(h);
  c.hello("op");
  auto sub = c.call("events.subscribe", R"({"select":[{"at":"Lamp#intensity"}],"policy":"latest","initial":true})");
  REQUIRE(result(sub));
  const std::string latest = str(result(sub), "subscription");
  CHECK(result(sub)->member("initial")->array()[0].member("value")->number == 0.5);
  auto every = c.call("events.subscribe", R"({"select":[{"at":"Marker#translation"}],"policy":"every"})");
  const std::string everyId = str(result(every), "subscription");

  // Two writes in one tick: latest collapses, every keeps both in order.
  c.call("update.submit", submitOne("Lamp#intensity", "0.25"));
  h.tick();
  auto frames = c.take("events.frame");
  REQUIRE(frames.size() == 1);
  const auto &changes = params(frames[0])->member("changes")->array();
  REQUIRE(changes.size() == 1);
  CHECK(str(&changes[0], "sub") == latest);
  CHECK(changes[0].member("value")->number == 0.25);
  // The frame precedes the processed status of the same tick.
  CHECK(c.take("update.status").size() == 2);

  auto *marker = node(h, "Marker");
  CHECK(h.rt->context().writeField(marker, "translation", std::any(x3d::core::SFVec3f{1, 0, 0})) == x3d::runtime::FieldWriteResult::Ok);
  CHECK(h.rt->context().writeField(marker, "translation", std::any(x3d::core::SFVec3f{2, 0, 0})) == x3d::runtime::FieldWriteResult::Ok);
  h.tick();
  frames = c.take("events.frame");
  REQUIRE(frames.size() == 1);
  const auto &ev = params(frames[0])->member("changes")->array();
  REQUIRE(ev.size() == 2);
  CHECK(str(&ev[0], "sub") == everyId);
  CHECK(ev[0].member("value")->array()[0].number == 1);
  CHECK(ev[1].member("value")->array()[0].number == 2);

  // No frame after the unsubscribe response carries the subscription.
  CHECK(h.rt->context().writeField(marker, "translation", std::any(x3d::core::SFVec3f{3, 0, 0})) == x3d::runtime::FieldWriteResult::Ok);
  CHECK(result(c.call("events.unsubscribe", R"({"subscription":")" + everyId + "\"}")));
  h.tick();
  CHECK(c.take("events.frame").empty());
  CHECK(errorKind(c.call("events.unsubscribe", R"({"subscription":")" + everyId + "\"}")) == "not_found");
  CHECK(errorKind(c.call("events.subscribe", R"({"select":[{"at":"Path#set_fraction"}]})")) == "denied");
}

TEST_CASE("x3drc events: a deleted node ends its selections") {
  Harness h;
  Client ed(h);
  ed.hello("ed");
  auto sub = result(ed.call("events.subscribe", R"({"select":[{"at":"Child#translation"}]})"));
  h.rt->context().detachNodes({node(h, "Child")});
  auto lost = ed.take("events.lost");
  REQUIRE(lost.size() == 1);
  CHECK(str(params(lost[0]), "reason") == "deleted");
  CHECK(str(params(lost[0]), "sub") == str(sub, "subscription"));
  CHECK(str(params(lost[0]), "at") == "Child#translation");
}

TEST_CASE("x3drc back-pressure: a stalled client overflows without stalling others") {
  rc::Limits l;
  l.softOutgoingBytes = 2000;
  l.hardOutgoingBytes = 1u << 20;
  Harness h(l);
  Client stalled(h), live(h);
  stalled.hello("op");
  live.hello("op");
  stalled.drain();
  const char *sel = R"({"select":[{"at":"Marker#translation"}],"policy":"every"})";
  auto ss = result(stalled.call("events.subscribe", sel));
  live.call("events.subscribe", sel);
  stalled.inbox.clear();
  auto *marker = node(h, "Marker");
  // The stalled client never drains its channel.
  std::string m;
  int liveFrames = 0;
  for (int i = 0; i < 60; ++i) {
    CHECK(h.rt->context().writeField(marker, "translation", std::any(x3d::core::SFVec3f{float(i), 0, 0})) == x3d::runtime::FieldWriteResult::Ok);
    h.tick();
    liveFrames += static_cast<int>(live.take("events.frame").size());
  }
  CHECK(liveFrames == 60);
  CHECK(stalled.ch->outgoingBytes() <= l.softOutgoingBytes + 500);
  // Draining lets the overflow notice through before the next frame.
  stalled.drain();
  stalled.inbox.clear();
  CHECK(h.rt->context().writeField(marker, "translation", std::any(x3d::core::SFVec3f{99, 0, 0})) == x3d::runtime::FieldWriteResult::Ok);
  h.tick();
  auto overflow = stalled.take("events.overflow");
  REQUIRE(overflow.size() == 1);
  CHECK(str(params(overflow[0]), "sub") == str(ss, "subscription"));
  CHECK(num(params(overflow[0]), "toTick") >= num(params(overflow[0]), "fromTick"));
  CHECK(stalled.take("events.frame").size() == 1);
}

TEST_CASE("x3drc back-pressure: a frame larger than the soft cap is still delivered") {
  rc::Limits l;
  l.softOutgoingBytes = 2000;
  l.hardOutgoingBytes = 1u << 20;
  Harness h(l);
  Client c(h);
  c.hello("op");
  result(c.call("events.subscribe", R"({"select":[{"at":"Big#point"},{"at":"Marker#translation"}]})"));
  c.drain();
  c.inbox.clear();
  std::vector<x3d::core::SFVec3f> points(400, x3d::core::SFVec3f{1.25f, 2.5f, 3.75f});
  REQUIRE(h.rt->context().writeField(node(h, "Big"), "point", std::any(points)) ==
          x3d::runtime::FieldWriteResult::Ok);
  REQUIRE(h.rt->context().writeField(node(h, "Marker"), "translation", std::any(x3d::core::SFVec3f{1, 2, 3})) ==
          x3d::runtime::FieldWriteResult::Ok);
  h.tick();
  auto frames = c.take("events.frame");
  REQUIRE(frames.size() == 1);
  bool sawLimit = false, sawMarker = false;
  for (const auto &ch : params(frames[0])->member("changes")->array()) {
    if (str(&ch, "field") == "point")
      sawLimit = str(ch.member("error")->member("data"), "kind") == "resource_limit";
    if (str(&ch, "field") == "translation") sawMarker = ch.member("value") != nullptr;
  }
  CHECK(sawLimit);
  CHECK(sawMarker);
  // Nothing was left dirty: quiet ticks send no more frames.
  h.tick();
  h.tick();
  CHECK(c.take("events.frame").empty());
}

TEST_CASE("x3drc back-pressure: a control message over the hard cap closes with 4008") {
  rc::Limits l;
  l.softOutgoingBytes = 100;
  l.hardOutgoingBytes = 600;
  Harness h(l);
  Client c(h);
  c.hello("op");
  for (int i = 0; i < 20 && h.server->sessionCount(); ++i) {
    c.ch->receive(R"({"jsonrpc":"2.0","id":1,"method":"session.ping"})");
    h.server->service();
  }
  int code = 0;
  std::string reason;
  CHECK(c.ch->closeRequested(code, reason));
  CHECK(code == 4008);
}

TEST_CASE("x3drc liveness: a host that stops ticking") {
  Harness h;
  Client c(h);
  c.hello("op");
  auto p = result(c.call("session.ping"));
  CHECK_FALSE(p->member("ticking")->boolean);
  CHECK(p->member("lastTickAgeMs")->isNull());
  auto s = result(c.call("update.submit", submitOne("Lamp#intensity", "0.1")));
  h.server->service();
  CHECK(c.take("update.status").empty()); // waits for a tick
  h.tick();
  CHECK(result(c.call("session.ping"))->member("ticking")->boolean);
  CHECK(states(c, str(s, "submission")).back() == "processed");
}

namespace {

/// Throws from update() once armed: a world fault mid-tick.
struct Bomb : x3d::runtime::System {
  bool armed = false;
  void attach(x3d::nodes::X3DNode *, x3d::runtime::X3DExecutionContext &) override {}
  void update(double, x3d::runtime::X3DExecutionContext &) override {
    if (armed) throw std::runtime_error("boom");
  }
};

} // namespace

TEST_CASE("x3drc: cancelling a tick at runtime entry leaves the server usable") {
  std::atomic<bool> stop{false};
  x3d::sdk::SessionOptions options;
  options.budget.cancel = &stop;
  Harness h({}, kScene, kPolicy, {}, std::move(options));
  Client c(h);
  c.hello("op");
  auto s = result(c.call("update.submit", submitOne("Lamp#intensity", "0.2")));
  REQUIRE(s);
  stop = true;
  CHECK_THROWS_AS(h.tick(), x3d::OperationCancelled);
  CHECK_FALSE(h.server->faulted());
  CHECK(states(c, str(s, "submission")) == std::vector<std::string>{"submitted", "cancelled"});
  stop = false;
  s = result(c.call("update.submit", submitOne("Lamp#intensity", "0.4")));
  REQUIRE(s);
  h.tick();
  CHECK(states(c, str(s, "submission")).back() == "processed");
}

TEST_CASE("x3drc faults: partial failure faults the world; no frame; selections lost") {
  Harness h;
  auto bomb = std::make_shared<Bomb>();
  h.rt->context().addSystem(bomb);
  Client c(h);
  c.hello("op");
  c.call("events.subscribe", R"({"select":[{"at":"Lamp#intensity"}]})");
  auto s1 = result(c.call("update.submit", submitOne("Lamp#intensity", "0.2")));
  auto s2 = result(c.call("update.submit", submitOne("Lamp#intensity", "0.3")));
  bomb->armed = true;
  h.tick();
  CHECK(h.server->faulted());
  CHECK(h.server->faultReason() ==
        "submission " + str(s1, "submission") + " at tick 1: boom");
  CHECK(c.take("events.frame").empty());
  auto st = c.take("update.status");
  REQUIRE(st.size() == 3);
  CHECK(str(params(st[1]), "state") == "failed");
  CHECK(str(params(st[1]), "effects") == "partialOrUnknown");
  CHECK(str(params(st[2]), "submission") == str(s2, "submission"));
  CHECK(str(params(st[2]), "state") == "cancelled");
  auto lost = c.take("events.lost");
  REQUIRE(lost.size() == 1);
  CHECK(str(params(lost[0]), "reason") == "faulted");
  CHECK(errorKind(c.call("update.submit", submitOne("Lamp#intensity", "0.4"))) == "faulted");
  (void)s1;
}

TEST_CASE("x3drc capture cost: many subscriptions to a large MF field") {
  Harness h;
  Client adm(h);
  adm.hello("adm");
  std::string big = "[";
  for (int i = 0; i < 1000; ++i) big += std::string(i ? "," : "") + "1,2,3";
  big += "]";
  REQUIRE(result(adm.call("update.submit", submitOne("Big#point", big))));
  h.tick();
  adm.take("update.status");
  std::string select = "[";
  for (int i = 0; i < 64; ++i) select += std::string(i ? "," : "") + R"({"at":"Big#point"})";
  select += "]";
  REQUIRE(result(adm.call("events.subscribe", R"({"select":)" + select + R"(,"policy":"latest"})")));
  // 64 selections x 1000 vectors: 192k numbers encoded per tick.
  const std::string again = submitOne("Big#point", big);
  // Report the best of five capture timings.
  double best = 1e9;
  for (int i = 0; i < 5; ++i) {
    adm.call("update.submit", again);
    const auto t0 = std::chrono::steady_clock::now();
    h.tick();
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    best = std::min(best, ms);
    const auto frames = adm.take("events.frame");
    REQUIRE(frames.size() == 1);
    const auto &changes = params(frames[0])->member("changes")->array();
    CHECK(changes.size() == 64);
    CHECK(std::all_of(changes.begin(), changes.end(), [](const auto &change) {
      const auto *value = change.member("value");
      return value && value->array().size() == 3000;
    }));
    adm.inbox.clear();
  }
  MESSAGE("best capture tick: " << best << " ms");
}

namespace {

/// A raw WebSocket client socket on 127.0.0.1:`port`, upgraded to x3drc.0.
/// `rcvbuf` is set before connecting, so the kernel holds little for a peer
/// that stops reading.
net::Socket wsConnect(std::uint16_t port, int rcvbuf = 0) {
  static const net::Library library;
  const net::Socket fd = net::open(AF_INET, SOCK_STREAM, 0);
  if (rcvbuf) net::setOption(fd, SOL_SOCKET, SO_RCVBUF, rcvbuf);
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

/// Send one masked text frame (an all-zero mask).
void wsSend(net::Socket fd, const std::string &payload) {
  std::string f(1, static_cast<char>(0x81));
  const std::size_t n = payload.size();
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

template <class F> bool serviceUntil(Harness &h, F done) {
  return waitUntil([&] {
    h.server->service();
    return done();
  });
}

// Find the listener's end of this loopback connection. The client's TCP
// receive window can keep the FIN behind unread data even after close().
net::Socket acceptedSocket(net::Socket client, std::uint16_t port) {
  sockaddr_in local{};
  socklen_t len = sizeof local;
  REQUIRE(::getsockname(client, reinterpret_cast<sockaddr *>(&local), &len) == 0);
  // Probe descriptors directly: /proc/self/fd is Linux-only.
#ifdef _WIN32
  constexpr net::Socket maxFd = 65536, step = 4; // handles are multiples of four
#else
  const int maxFd = static_cast<int>(std::clamp(::sysconf(_SC_OPEN_MAX), 1024L, 65536L)), step = 1;
#endif
  for (net::Socket fd = 0; fd < maxFd; fd += step) {
    sockaddr_in peer{}, server{};
    len = sizeof peer;
    if (::getpeername(fd, reinterpret_cast<sockaddr *>(&peer), &len) != 0 ||
        peer.sin_family != AF_INET || peer.sin_port != local.sin_port) continue;
    len = sizeof server;
    if (::getsockname(fd, reinterpret_cast<sockaddr *>(&server), &len) == 0 &&
        server.sin_family == AF_INET && ntohs(server.sin_port) == port) return fd;
  }
  return net::kNoSocket;
}

bool isSocket(net::Socket fd) {
  int type = 0;
  socklen_t len = sizeof type;
  return ::getsockopt(fd, SOL_SOCKET, SO_TYPE, reinterpret_cast<char *>(&type), &len) == 0;
}

} // namespace

TEST_CASE("x3drc websocket: a server that outlives its listener ends the listener's sessions safely") {
  Harness h;
  rc::WebSocketOptions wo;
  wo.port = 0;
  auto ws = std::make_unique<rc::WebSocketListener>(*h.server, rc::Policy::parse(kPolicy), wo);
  const net::Socket fd = wsConnect(ws->port());
  REQUIRE(serviceUntil(h, [&] { return h.server->sessionCount() == 1; }));
  // The host stops listening and keeps ticking: ending the session wakes the
  // transport, which must not reach the destroyed listener.
  ws.reset();
  h.server->service();
  h.tick();
  CHECK(h.server->sessionCount() == 0);
  net::close(fd);
}

TEST_CASE("x3drc websocket: no other program can take the listener's port") {
  Harness h;
  rc::WebSocketOptions wo;
  wo.port = 0;
  rc::WebSocketListener ws(*h.server, rc::Policy::parse(kPolicy), wo);
  // On Windows SO_REUSEADDR takes over a port that did not claim it, and this
  // program would then collect the tokens that clients send.
  const net::Socket thief = net::open(AF_INET, SOCK_STREAM, 0);
  net::setOption(thief, SOL_SOCKET, SO_REUSEADDR, 1);
  sockaddr_in a{};
  a.sin_family = AF_INET;
  a.sin_port = htons(ws.port());
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  CHECK(::bind(thief, reinterpret_cast<sockaddr *>(&a), sizeof a) != 0);
  net::close(thief);
  net::close(wsConnect(ws.port()));
}

TEST_CASE("x3drc websocket: a peer that stops reading is dropped closeTimeout after its session ends") {
  std::string points;
  for (int i = 0; i < 4000; ++i) points += "1.25 2.5 3.75 ";
  const std::string scene = "<X3D profile='Interchange' version='4.0'><Scene><Shape><PointSet>"
                            "<Coordinate DEF='C' point='" + points + "'/></PointSet></Shape></Scene></X3D>";
  rc::Limits limits;
  limits.softOutgoingBytes = 64u << 10;
  limits.hardOutgoingBytes = 2u << 20;
  limits.maxSessions = 1;
  Harness h(limits, scene.c_str(), R"({"tokens": {"ed": "editor"}})");
  rc::WebSocketOptions wo;
  wo.port = 0;
  wo.closeTimeout = std::chrono::milliseconds(200);
  rc::WebSocketListener ws(*h.server, rc::Policy::parse(R"({"tokens": {"ed": "editor"}})"), wo);
  const net::Socket fd = wsConnect(ws.port(), 4096);
  const net::Socket accepted = acceptedSocket(fd, ws.port());
  REQUIRE(accepted != net::kNoSocket);
  REQUIRE(serviceUntil(h, [&] { return h.server->sessionCount() == 1; }));
  wsSend(fd, R"({"jsonrpc":"2.0","id":0,"method":"session.hello","params":{"protocol":{"min":"0.1","max":"0.1"},"auth":{"token":"ed"}}})");
  // Each read answers with about 60 KB; the peer never reads them, so the
  // responses pass the hard cap and the server ends the session with 4008.
  for (int i = 1; i <= 80; ++i)
    wsSend(fd, R"({"jsonrpc":"2.0","id":)" + std::to_string(i) +
                   R"(,"method":"scene.read","params":{"fields":["C#point"]}})");
  REQUIRE(serviceUntil(h, [&] { return h.server->sessionCount() == 0; }));
  // The session slot is free at once; the socket goes closeTimeout later,
  // with what it had queued, while the peer still reads nothing.
  REQUIRE(waitUntil([&] { return !isSocket(accepted); }));
  std::size_t received = 0;
  bool ended = false;
  char buf[65536];
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(30);
  while (!ended && std::chrono::steady_clock::now() < end) {
    net::PollEntry p{fd, POLLIN, 0};
    if (net::poll(&p, 1, 100) <= 0) continue;
    const std::ptrdiff_t n = net::recv(fd, buf, sizeof buf);
    if (n <= 0) ended = true;
    else received += static_cast<std::size_t>(n);
  }
  CHECK(ended);
  // Kept open, the connection would deliver the whole queue (past the hard cap) first.
  CHECK(received < limits.hardOutgoingBytes);
  net::close(fd);
}

TEST_CASE("x3drc websocket: a peer that is still sending gets the close code") {
  Harness h;
  rc::WebSocketOptions wo;
  wo.port = 0;
  wo.closeTimeout = std::chrono::milliseconds(1000);
  rc::WebSocketListener ws(*h.server, rc::Policy::parse(kPolicy), wo);
  const net::Socket fd = wsConnect(ws.port());
  const net::Socket accepted = acceptedSocket(fd, ws.port());
  REQUIRE(accepted != net::kNoSocket);
  // An unmasked frame is a protocol error (1002). The peer reads nothing until
  // the server has answered, and sends more after that.
  REQUIRE(net::send(fd, "\x81\x01x", 3) == 3);
  net::PollEntry p{fd, POLLIN, 0};
  REQUIRE(net::poll(&p, 1, 5000) == 1);
  std::this_thread::sleep_for(std::chrono::milliseconds(50));
  for (int i = 0; i < 3; ++i) {
    CHECK(net::send(fd, "more", 4) == 4);
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
  std::string got;
  char buf[256];
  std::ptrdiff_t n = 0;
  while ((n = net::recv(fd, buf, sizeof buf)) > 0) got.append(buf, static_cast<std::size_t>(n));
  CHECK(n == 0); // an orderly end, not a reset
  REQUIRE(got.size() >= 4);
  CHECK(got[0] == '\x88');
  CHECK(((std::uint8_t(got[2]) << 8) | std::uint8_t(got[3])) == 1002);
  // A peer that never closes its side is dropped closeTimeout later.
  CHECK(waitUntil([&] { return !isSocket(accepted); }));
  net::close(fd);
}

TEST_CASE("x3drc submit: appends cannot grow a field past maxMessageBytes") {
  rc::Limits limits;
  limits.maxMessageBytes = 2048;
  Harness h(limits);
  Client c(h);
  c.hello("op");
  std::string ops;
  for (int i = 0; i < 20; ++i) ops += std::string(i ? "," : "") + R"({"op":"append","at":"Path#keyValue","value":0.123456})";
  std::string failed;
  for (int round = 0; round < 40 && failed.empty(); ++round) {
    auto r = c.call("update.submit", "{\"ops\":[" + ops + "]}");
    REQUIRE(result(r));
    h.tick();
    for (auto &m : c.take("update.status"))
      if (str(params(m), "state") == "failed") failed = str(params(m)->member("error")->member("data"), "limit");
  }
  CHECK(failed == "maxMessageBytes");
  // What the field holds still reads back in one message.
  auto read = c.call("scene.read", R"({"fields":["Path#keyValue"]})");
  CHECK(result(read)->member("fields")->array()[0].member("value"));
}

TEST_CASE("x3drc policy: token lookup and errors that keep tokens out of messages") {
  const auto p = rc::Policy::parse(R"({"tokens": {"alpha-secret": "operator", "beta": "admin"}})");
  CHECK(p.roleOf("alpha-secret") == rc::Role::Operator);
  CHECK(p.roleOf("beta") == rc::Role::Admin);
  CHECK_FALSE(p.roleOf("alpha-secre"));
  CHECK_FALSE(p.roleOf("alpha-secretX"));
  CHECK_FALSE(p.roleOf(""));
  try {
    rc::Policy::parse(R"({"tokens": {"hunter2-token": "superuser"}})");
    FAIL("an unknown role parses");
  } catch (const std::runtime_error &e) {
    CHECK(std::string(e.what()).find("hunter2") == std::string::npos);
    CHECK(std::string(e.what()).find("tokens[0]") != std::string::npos);
  }
}
