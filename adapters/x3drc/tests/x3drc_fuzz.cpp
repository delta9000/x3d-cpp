// libFuzzer harness for X3DRC request handling. The input is newline-separated
// JSON-RPC messages sent on one loopback connection after an admin hello; the
// server services and ticks after each one. Protocol errors are expected
// replies; crashes, sanitizer reports and escaping exceptions are failures.

#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>

#include "x3drc/server.hpp"

#include <x3d/sdk.hpp>

namespace {

const char *const kScene = R"(<X3D profile='Full' version='4.0'><Scene>
  <Transform DEF='Marker'><Shape DEF='Sh'><Appearance DEF='Ap'><Material DEF='M'/></Appearance><Box/></Shape></Transform>
  <PointLight DEF='Lamp' intensity='0.5'/>
  <Group DEF='Root'><Transform DEF='Child'/><Inline DEF='In' load='false'/></Group>
  <TimeSensor DEF='Clock' loop='true' cycleInterval='0.1'/>
  <ScalarInterpolator DEF='Path' key='0 1' keyValue='0 1'/>
  <Coordinate DEF='Big' point='0 0 0 1 1 1'/>
  <Switch DEF='Sw' whichChoice='0'><Transform/><Transform/></Switch>
  <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Path' toField='set_fraction'/>
</Scene></X3D>)";

const char *const kPolicy = R"({
  "tokens": {"adm": "admin", "ed": "editor"},
  "expose": [{"at": "Marker", "fields": ["*"]}, {"at": "Lamp", "fields": ["*"]},
             {"at": "Root", "fields": ["*"]}, {"at": "Path", "fields": ["*"]},
             {"at": "Big", "fields": ["*"]}, {"at": "Sw", "fields": ["*"]},
             {"at": "Sh", "fields": ["*"]}, {"at": "M", "fields": ["*"]}]
})";

void drain(x3d::x3drc::Channel &ch) {
  std::string m;
  while (ch.popOutgoing(m)) {
  }
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  auto session = x3d::sdk::RuntimeSession::create(x3d::sdk::parseDocument(kScene, x3d::sdk::Encoding::XML));
  x3d::x3drc::ServerOptions options;
  options.policy = x3d::x3drc::Policy::parse(kPolicy);
  auto server = std::make_unique<x3d::x3drc::Server>(*session, options);
  auto ch = server->open({});
  if (!ch) return 0;
  ch->receive(R"({"jsonrpc":"2.0","id":0,"method":"session.hello","params":{"protocol":{"min":"0.1","max":"0.1"},"auth":{"token":"adm"}}})");
  server->service();
  drain(*ch);
  const std::string_view in(reinterpret_cast<const char *>(data), size);
  double now = 0;
  std::size_t start = 0, messages = 0;
  while (start <= in.size() && messages++ < 64) {
    const std::size_t end = std::min(in.find('\n', start), in.size());
    ch->receive(std::string(in.substr(start, end - start)));
    server->tick(now += 0.02);
    drain(*ch);
    start = end + 1;
  }
  ch->closedByPeer();
  server->service();
  return 0;
}
