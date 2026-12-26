// A lapidary masks one of two adjacent crown facets before checking
// their inclinations. The source mesh was prepared for smooth shading.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <string>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  constexpr auto jig = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape DEF="Crown">
    <InlineGeometry DEF="Stone" description="Crown facets" solid="true" smooth="false" url='"cut.x3d"'>
      <MetadataBoolean containerField="metadata" name="exposed" reference="urn:lapidary:facet-order" value="false true"/>
    </InlineGeometry>
  </Shape></Scene></X3D>)";
  sdk::InlineResolver cut = [](const auto &urls,
                               const auto &) -> std::shared_ptr<sdk::Scene> {
    if (urls.at(0) != "cut.x3d")
      return {};
    return std::make_shared<sdk::Scene>(sdk::parseDocument(R"(
  <X3D profile="Full" version="4.1"><Scene><Shape>
   <IndexedFaceSet coordIndex="0 1 2 -1 1 3 2 -1" creaseAngle="3.14" solid="false">
    <Coordinate point="-.003 0 0  0 0 .003  0 .005 .003  .004 0 0"/>
   </IndexedFaceSet>
  </Shape></Scene></X3D>)",
                                                           sdk::Encoding::XML)
                                            .scene);
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(jig, sdk::Encoding::XML, "", {}, cut));
  const auto &defs = s->scene().defs;
  auto mask = sdk::readField<SFNode>(*defs.at("Stone"), "metadata").value();
  if (!mask || sdk::readField<std::string>(*mask, "reference") !=
                   "urn:lapidary:facet-order")
    return 1;
  const auto exposed = sdk::readField<MFBool>(*mask, "value").value();
  auto gem = sdk::readField<SFNode>(*defs.at("Crown"), "geometry").value();
  if (!gem || sdk::readField<float>(*gem, "creaseAngle") != 0)
    return 2;
  const auto mesh = s->extractor().item(s->fullSnapshot().added.at(0)).mesh;
  if (!mesh || !mesh->solid || mesh->indices.size() != 3 * exposed.size())
    return 3;
  double degrees = 0;
  for (std::size_t i = 0; i < exposed.size(); ++i) {
    if (!exposed[i])
      continue;
    for (int k = 0; k < 3; ++k)
      degrees += std::acos(mesh->normals.at(mesh->indices[3 * i + k]).z) * 60 /
                 std::numbers::pi;
  }
  std::cout << "Exposed facet inclination " << degrees << " degrees\n";
  return !(std::abs(degrees - 36.869898) < .001);
}
