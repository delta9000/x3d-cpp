// Choose the first supported gate for a reel with 2,880 perforations
// along one edge. A three-perforation format yields more frames.
#include "x3d/ext.hpp"
#include "x3d/nodes/MetadataInteger.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;

class FilmGate final : public x3d::nodes::MetadataInteger {
public:
  explicit FilmGate(int perforations) {
    setName(std::string{"perforationsPerFrame"});
    setValue({perforations});
  }
  std::string nodeTypeName() const override { return "FilmGate"; }
  int completeFrames(int holes) const {
    const auto &pitch = getValue();
    return pitch.size() == 1 && pitch.front() > 0 ? holes / pitch.front() : 0;
  }
};

int main() {
  ext::ExtensionRegistry gates;
  auto addFormat = [&](std::string urn, int pitch) {
    gates.add({.urn = urn,
               .name = "FilmGate",
               .factory = [pitch] { return std::make_shared<FilmGate>(pitch); },
               .fields = std::vector<std::string>{"value"}});
  };
  addFormat("urn:studio:four-perf", 4);
  const auto first = ext::install(gates, {});
  addFormat("urn:studio:three-perf", 3);
  const auto updated = ext::install(gates, {});

  auto seconds = [](const sdk::ProtoDeclarationResolver &resolve) {
    auto reel = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
      <ExternProtoDeclare name="Gate" url='"urn:studio:three-perf" "urn:studio:four-perf"'>
        <field name="value" type="MFInt32" accessType="inputOutput"/>
      </ExternProtoDeclare>
      <ProtoInstance DEF="Scan" name="Gate"/>
    </Scene></X3D>)",
                                   sdk::Encoding::XML, "", resolve);
    const auto gate =
        std::dynamic_pointer_cast<FilmGate>(reel.scene.resolve("Scan"));
    if (!gate || !reel.protoWarnings.empty() || gate->completeFrames(2) != 0)
      return -1.0;
    return gate->completeFrames(2880) / 24.0;
  };
  const auto original = seconds(first), current = seconds(updated);
  std::cout << "At 24 fps the installed gate yields " << original
            << " s, refreshed gate " << current << " s\n";
  return !(original == 30 && current == 40);
}
