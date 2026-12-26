// Replay a bakery order from JSON. Only reserved slices of a circular
// tart get a piped arc along the outer rim.
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <memory>
#include <numbers>
#include <string>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  constexpr auto order = R"(<X3D profile="Full" version="4.1"><Scene>
  <Shape DEF="Tart"><InlineGeometry DEF="Tin" description="Dessert tray" url='"tin.x3d"' solid="true">
   <MetadataSet name="order" reference="urn:tart:order" containerField="metadata">
    <MetadataString name="batch" reference="urn:tart:recipe" value='"pear"' containerField="metadata"/>
    <MetadataBoolean name="reserved" reference="urn:tart:wedges" value="true false true true false false true true" containerField="value">
      <MetadataInteger name="slices" reference="urn:tart:cut" value="8" containerField="metadata"/>
    </MetadataBoolean>
   </MetadataSet>
  </InlineGeometry></Shape>
 </Scene></X3D>)";
  int tins = 0;
  sdk::InlineResolver tin = [&](const auto &urls,
                                const auto &) -> std::shared_ptr<sdk::Scene> {
    if (urls.at(0) != "tin.x3d")
      return {};
    ++tins;
    return std::make_shared<sdk::Scene>(sdk::parseDocument(R"(
   <X3D profile="Full" version="4.1"><Scene><Shape><Cylinder radius=".12" height=".03"/></Shape></Scene></X3D>)",
                                                           sdk::Encoding::XML)
                                            .scene);
  };
  auto doc = sdk::parseDocument(order, sdk::Encoding::XML, "", {}, tin);
  auto replay = sdk::parseDocument(sdk::JsonWriter{}.writeDocument(doc),
                                   sdk::Encoding::JSON, "", {}, tin);
  auto &defs = replay.scene.defs;
  auto meta = [](const SFNode &node) {
    return sdk::readField<SFNode>(*node, "metadata").value();
  };
  auto geom = sdk::readField<SFNode>(*defs.at("Tart"), "geometry").value();
  auto records = meta(defs.at("Tin"));
  if (tins != 2 || meta(geom) ||
      sdk::readField<std::string>(*records, "reference") != "urn:tart:order")
    return 1;
  auto batch = sdk::readField<MFString>(*meta(records), "value").value().at(0);
  auto list = sdk::readField<MFNode>(*records, "value").value();
  if (list.size() != 1 || batch != "pear")
    return 2;
  auto paid = sdk::readField<MFBool>(*list[0], "value").value();
  auto cuts = sdk::readField<MFInt32>(*meta(list[0]), "value").value().at(0);
  if (cuts <= 0 || paid.size() != static_cast<std::size_t>(cuts))
    return 3;
  auto cm = 200 * std::numbers::pi *
            sdk::readField<float>(*geom, "radius").value() *
            std::count(paid.begin(), paid.end(), true) / cuts;
  std::cout << batch << " tart requires " << cm << " cm of piping\n";
  return !(std::abs(cm - 47.12389) < .0001);
}
