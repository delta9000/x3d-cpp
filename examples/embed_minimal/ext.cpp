// The opt-in extension layer (x3d_cpp::ext, -DX3D_EMBED_EXT=ON): load a scene
// that uses the RoomGroup extension node through its fallback PROTO, attach the
// CAVE input nodes and look the same node up in the native resolver.
//
// Run: x3d_embed_ext <checkout>/runtime/ext/protos
#include <x3d/session.hpp>
#include <x3d/ext.hpp>

#include <iostream>

int main(int argc, char **argv) {
  if (argc != 2) {
    std::cerr << "usage: x3d_embed_ext <checkout>/runtime/ext/protos\n";
    return 1;
  }
  const std::string text = R"(<X3D profile='Full' version='4.0'><Scene>
    <ExternProtoDeclare name='RoomGroup' url='"cave-fallbacks.x3d#RoomGroup"'>
      <field name='children' type='MFNode' accessType='inputOutput'/>
    </ExternProtoDeclare>
    <ProtoInstance name='RoomGroup'><fieldValue name='children'>
      <Shape><Box/></Shape>
    </fieldValue></ProtoInstance>
  </Scene></X3D>)";
  // Read the distributed fallback PROTOs from the directory in argv[1].
  auto doc = x3d::sdk::parseDocument(text, x3d::sdk::Encoding::XML, argv[1]);
  if (!doc.protoWarnings.empty()) return 2;
  auto session = x3d::sdk::RuntimeSession::create(std::move(doc));
  auto input = x3d::ext::installCaveInput(session->scene(), session->context());
  if (!x3d::ext::install()({x3d::ext::kRoomGroupUrn}, "")) return 3;
  if (session->fullSnapshot().added.size() != 1) return 4;
  std::cout << "ext target, native resolver, and fallback: PASS\n";
}
