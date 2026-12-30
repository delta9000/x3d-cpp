// libFuzzer harness for X3DRC request handling. The input is newline-separated
// JSON-RPC messages. A line that starts with "@" goes, without it, to an editor's
// loopback connection, any other to an admin's; the server services and ticks
// after each one. Protocol errors are expected replies; crashes, sanitizer
// reports, escaping exceptions and code that an editor brought in are failures.

#include <cstddef>
#include <algorithm>
#include <cstdint>
#include <cstdlib>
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
  <ProtoDeclare name='Hut'><ProtoInterface><field name='things' type='MFNode' accessType='inputOutput'/></ProtoInterface>
    <ProtoBody><Group><IS><connect nodeField='children' protoField='things'/></IS></Group></ProtoBody></ProtoDeclare>
  <ProtoInstance DEF='Home' name='Hut'><fieldValue name='things'><Group DEF='Bed'/></fieldValue></ProtoInstance>
  <ROUTE fromNode='Clock' fromField='fraction_changed' toNode='Path' toField='set_fraction'/>
</Scene></X3D>)";

const char *const kPolicy = R"({
  "tokens": {"adm": "admin", "ed": "editor"}, "structure": "editor",
  "urls": ["data:", "https://art.example/a/"],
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

/// Nodes that only an admin may add.
std::size_t outsideNodes(x3d::sdk::RuntimeSession &session) {
  std::size_t n = 0;
  for (const auto *node : session.context().sceneNodes()) {
    const std::string type = node->nodeTypeName();
    n += type == "Script" || type == "Inline" || type == "ComposedShader" || type == "MicrophoneSource" ||
         type == "ReceiverPdu";
  }
  return n;
}

} // namespace

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t *data, std::size_t size) {
  x3d::sdk::SessionOptions pointing;
  pointing.interaction.pointingSensors = pointing.interaction.anchors = true;
  auto session = x3d::sdk::RuntimeSession::create(x3d::sdk::parseDocument(kScene, x3d::sdk::Encoding::XML), std::move(pointing));
  x3d::x3drc::ServerOptions options;
  options.policy = x3d::x3drc::Policy::parse(kPolicy);
  options.picture = [](x3d::runtime::RuntimeSession &, const x3d::runtime::SessionView &, int width, int height) {
    x3d::x3drc::PictureReply reply;
    reply.png.assign(static_cast<std::size_t>(width) * static_cast<std::size_t>(height), 'x');
    reply.empty = {"nothing"};
    return reply;
  };
  auto server = std::make_unique<x3d::x3drc::Server>(*session, options);
  const auto join = [&](const std::string &token) {
    auto ch = server->open({});
    if (!ch) std::abort();
    ch->receive(R"({"jsonrpc":"2.0","id":0,"method":"session.hello","params":{"protocol":{"min":"0.1","max":"0.2"},"auth":{"token":")" +
                token + "\"}}}");
    server->service();
    drain(*ch);
    return ch;
  };
  auto admin = join("adm"), editor = join("ed");
  const auto before = outsideNodes(*session);
  bool byAdmin = false;
  const std::string_view in(reinterpret_cast<const char *>(data), size);
  double now = 0;
  std::size_t start = 0, messages = 0;
  while (start <= in.size() && messages++ < 64) {
    const std::size_t end = std::min(in.find('\n', start), in.size());
    auto line = in.substr(start, end - start);
    const bool toEditor = line.starts_with('@');
    if (toEditor) line.remove_prefix(1);
    else byAdmin = true;
    (toEditor ? editor : admin)->receive(std::string(line));
    server->tick(now += 0.02);
    drain(*admin);
    drain(*editor);
    start = end + 1;
  }
  if (!byAdmin && outsideNodes(*session) > before) std::abort();
  admin->closedByPeer();
  editor->closedByPeer();
  server->service();
  return 0;
}
