// A player-piano repair viewer overlays a tracker bar on blank stock.
// Cache each perforation pitch for one refresh period.
#include "AssetResolver.hpp"
#include "x3d/sdk.hpp"
#include <cstdint>
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  sdk::SessionOptions options;
  std::uint64_t last = 0;
  int pitches = 0;
  std::string overlay;
  options.meshOptions.shaders.resolver = [&](const std::string &key,
                                             sdk::AssetKind kind) {
    if (key != "ruler" || kind != sdk::AssetKind::Shader)
      return sdk::AssetResult::makeFailed();
    auto generation = x3d::runtime::extract::RefreshScope::current();
    if (overlay.empty() || generation > last) {
      ++pitches;
      last = generation;
      overlay = "void main(){gl_FragColor=vec4(step(1.0,mod(gl_FragCoord.x," +
                std::to_string(pitches == 1 ? 6 : 4) + ".0)));}";
    }
    return sdk::AssetResult::makeReady({overlay.begin(), overlay.end()});
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><ProgramShader DEF="Bar" language="GLSL">
      <MetadataInteger containerField="metadata" name="paperPixels" reference="urn:roll:preview" value="192"/>
      <ShaderProgram type="VERTEX"><![CDATA[void main(){gl_Position=ftransform();}]]></ShaderProgram>
      <ShaderProgram type="FRAGMENT" url='"ruler"' autoRefresh="4" autoRefreshTimeLimit="4"/>
    </ProgramShader></Appearance><Rectangle2D/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  auto meta =
      sdk::readField<x3d::core::SFNode>(*s->scene().defs.at("Bar"), "metadata")
          .value();
  if (!meta)
    return 1;
  int width = sdk::readField<x3d::core::MFInt32>(*meta, "value").value().at(0);
  auto slots = [&](double t) {
    s->tick(t);
    auto id = s->fullSnapshot().added.at(0);
    const auto &source =
        s->extractor().item(id).shaderProgram.value().stages.at(1).source;
    const std::string needle = "gl_FragCoord.x,";
    auto start = source.find(needle);
    if (start == std::string::npos)
      return -1;
    int spacing = std::stoi(source.substr(start + needle.size()));
    return spacing > 0 ? width / spacing : -1;
  };
  int old = slots(0), fine = slots(4);
  if (slots(8) != fine || pitches != 2 || last == 0)
    return 2;
  std::cout << old << " to " << fine << " tracks over " << width << " pixels\n";
  return old != 32 || fine != 48;
}
