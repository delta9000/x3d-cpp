// Sponsor changes at half-time. The signed-off banner must stay visible
// until the operator takes a refreshed shader live.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>

namespace sdk = x3d::sdk;
int main() {
  const std::string home = "void main(){gl_FragColor=vec4(0.,1.,0.,1.);}";
  const std::string away = "void main(){gl_FragColor=vec4(1.,0.,0.,1.);}";
  bool change = false;
  int deliveries = 0;
  sdk::SessionOptions opts;
  opts.meshOptions.shaders.resolver = [&](const std::string &url,
                                          sdk::AssetKind k) {
    if (url != "sponsor.frag" || k != sdk::AssetKind::Shader)
      return sdk::AssetResult::makeFailed();
    ++deliveries;
    const auto &source = change ? away : home;
    return sdk::AssetResult::makeReady({source.begin(), source.end()});
  };
  auto board = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Shape><Appearance><ComposedShader DEF="Banner" language="GLSL">
      <ShaderPart type="VERTEX" load="false"><![CDATA[void main(){gl_Position=ftransform();}]]></ShaderPart>
      <ShaderPart DEF="Colour" type="FRAGMENT" url='"sponsor.frag"' autoRefresh="2" autoRefreshTimeLimit="2">
        <MetadataFloat containerField="metadata" name="approvedAt" reference="urn:banner:seconds" value="3.5"/>
      </ShaderPart>
    </ComposedShader></Appearance><Rectangle2D/></Shape>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      opts);
  board->tick(0);
  auto id = board->fullSnapshot().added.at(0);
  if (!board->extractor().item(id).shaderProgram) {
    std::cerr
        << "No shader program for the banner. Check vertex stage loading.\n";
    return 5;
  }
  const auto &defs = board->scene().defs;
  auto meta =
      sdk::readField<x3d::core::SFNode>(*defs.at("Colour"), "metadata").value();
  if (!meta)
    return 1;
  auto approved =
      sdk::readField<x3d::core::MFFloat>(*meta, "value").value().at(0);
  auto colour = [&](double time) {
    board->tick(time);
    board->delta();
    const auto &program = board->extractor().item(id).shaderProgram;
    if (!program || program->stages.size() < 2)
      return std::string{};
    return program->stages.at(1).source;
  };
  change = true;
  deliveries = 0;
  if (colour(1) != home || deliveries || colour(2) != home || deliveries != 1)
    return 2;
  if (board->context().postEvent(defs.at("Banner").get(), "activate", true) !=
          sdk::FieldWriteResult::Ok ||
      colour(approved) != away)
    return 3;
  deliveries = 0;
  if (colour(4) != away || deliveries)
    return 4;
  auto delay =
      approved -
      sdk::readField<double>(*defs.at("Colour"), "autoRefresh").value();
  std::cout << "Held old banner for " << delay << " s after delivery\n";
  return delay != 1.5;
}
