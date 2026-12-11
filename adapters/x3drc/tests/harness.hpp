// Loopback harness for the X3DRC server tests: a scene, a server ticked by the
// test, and clients that speak JSON-RPC through Channels.
#ifndef X3DRC_TEST_HARNESS_HPP
#define X3DRC_TEST_HARNESS_HPP

#include "JsonLite.hpp"
#include "x3drc/server.hpp"

#include <x3d/sdk.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace x3drc_test {

using JsonValue = x3d::json::Value;
using Msg = std::shared_ptr<const JsonValue>; ///< shares its Document

template <class F> bool waitUntil(F ready) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  while (!ready()) {
    if (std::chrono::steady_clock::now() >= deadline) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return true;
}

inline const char *kScene = R"(<X3D profile='Immersive' version='4.0'><Scene>
  <Transform DEF='Marker'/>
  <PointLight DEF='Lamp' intensity='0.5'/>
  <Group DEF='Root'><Transform DEF='Child'/></Group>
  <ScalarInterpolator DEF='Path' key='0 1' keyValue='0 1'/>
  <Transform DEF='A::B'/>
  <Transform DEF='$x'/>
  <Transform DEF='a%41'/>
  <Anchor DEF='Link' url='"a.x3d"'/>
  <Fog DEF='F' fogType='LINEAR'/>
  <Shape DEF='Sh'><Appearance DEF='Ap'><Material DEF='Secret'/></Appearance></Shape>
  <Coordinate DEF='Big'/>
  <EspduTransform DEF='Dis'/>
</Scene></X3D>)";

inline const char *kPolicy = R"({
  "tokens": {"obs": "observer", "op": "operator", "ed": "editor", "adm": "admin"},
  "expose": [
    {"at": "Lamp", "fields": ["intensity", "on", "color"], "ranges": {"intensity": [0, 1]},
     "labels": {"intensity": "Key light"}},
    {"at": "Marker", "fields": ["*"]},
    {"at": "Path", "fields": ["keyValue", "key"]},
    {"at": "F", "fields": ["fogType"]},
    {"at": "Sh", "fields": ["*"]},
    {"at": "Link", "fields": ["url", "description"]},
    {"at": "Dis", "fields": ["address", "translation"]},
    {"at": "Big", "fields": ["point"]},
    {"at": "A%3A%3AB", "fields": ["translation"]},
    {"at": "%24x", "fields": ["translation"]},
    {"at": "a%2541", "fields": ["translation"]}
  ]
})";

struct Harness {
  std::unique_ptr<x3d::sdk::RuntimeSession> rt;
  std::unique_ptr<x3d::x3drc::Server> server;
  double now = 0;

  explicit Harness(x3d::x3drc::Limits limits = {}, const char *scene = kScene,
                   const char *policy = kPolicy, std::function<void(const std::string &)> audit = {},
                   x3d::sdk::SessionOptions options = {}) {
    rt = x3d::sdk::RuntimeSession::create(x3d::sdk::parseDocument(scene, x3d::sdk::Encoding::XML), std::move(options));
    x3d::x3drc::ServerOptions o;
    o.policy = x3d::x3drc::Policy::parse(policy);
    o.limits = limits;
    o.audit = std::move(audit);
    server = std::make_unique<x3d::x3drc::Server>(*rt, o);
  }
  void tick() { server->tick(now += 0.01); }
};

struct Client {
  Harness &h;
  std::shared_ptr<x3d::x3drc::Channel> ch;
  std::vector<Msg> inbox; ///< notifications and responses not yet taken
  std::vector<Msg> kept;  ///< every response, so pointers into them stay valid
  int nextId = 1;

  explicit Client(Harness &harness, x3d::x3drc::ChannelInfo info = {}) : h(harness) {
    ch = h.server->open(std::move(info));
  }

  void drain() {
    std::string m;
    while (ch->popOutgoing(m)) {
      auto doc = std::make_shared<const x3d::json::Document>(x3d::json::parseComplete(m));
      inbox.push_back(Msg(doc, doc->get()));
    }
  }

  /// Send raw text and service the server; returns the messages that came back.
  std::vector<Msg> raw(const std::string &text) {
    ch->receive(text);
    h.server->service();
    drain();
    auto out = inbox;
    inbox.clear();
    return out;
  }

  /// A request; returns its response and keeps notifications in the inbox.
  Msg call(const std::string &method, const std::string &params = "{}") {
    const int id = nextId++;
    ch->receive(R"({"jsonrpc":"2.0","id":)" + std::to_string(id) + R"(,"method":")" + method +
                R"(","params":)" + params + "}");
    h.server->service();
    drain();
    for (auto it = inbox.begin(); it != inbox.end(); ++it) {
      const JsonValue *rid = (*it)->member("id");
      if (rid && rid->isNumber() && rid->number == id) {
        Msg m = *it;
        inbox.erase(it);
        kept.push_back(m);
        return m;
      }
    }
    return nullptr;
  }

  Msg hello(const std::string &token, const std::string &extra = "") {
    return call("session.hello", R"({"protocol":{"min":"0.1","max":"0.1"},"auth":{"token":")" + token +
                                     R"("},"client":{"name":"test"})" + extra + "}");
  }

  /// Notifications of `method` received so far (taken from the inbox).
  std::vector<Msg> take(const std::string &method) {
    drain();
    std::vector<Msg> out;
    for (auto it = inbox.begin(); it != inbox.end();) {
      const JsonValue *m = (*it)->member("method");
      if (m && m->str() == method) {
        out.push_back(*it);
        it = inbox.erase(it);
      } else {
        ++it;
      }
    }
    return out;
  }
};

inline const JsonValue *result(const Msg &m) { return m ? m->member("result") : nullptr; }
inline const JsonValue *error(const Msg &m) { return m ? m->member("error") : nullptr; }
inline int errorCode(const Msg &m) {
  auto e = error(m);
  return e ? static_cast<int>(e->member("code")->number) : 0;
}
inline std::string errorKind(const Msg &m) {
  auto e = error(m);
  if (!e || !e->member("data")) return {};
  auto k = e->member("data")->member("kind");
  return k ? std::string(k->str()) : std::string();
}
inline const JsonValue *params(const Msg &m) { return m ? m->member("params") : nullptr; }
inline std::string str(const JsonValue *v, const char *key) {
  auto m = v ? v->member(key) : nullptr;
  return m && m->isString() ? std::string(m->str()) : std::string();
}
inline double num(const JsonValue *v, const char *key) {
  auto m = v ? v->member(key) : nullptr;
  return m && m->isNumber() ? m->number : -1;
}

} // namespace x3drc_test

#endif
