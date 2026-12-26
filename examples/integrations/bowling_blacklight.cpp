// Compare light spill on a white pin two metres from a neighbouring
// lane's ultraviolet novelty effect, using synthetic detector counts.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
namespace sdk = x3d::sdk;
int main() {
  sdk::InlineResolver lane = [](const auto &url,
                                const auto &) -> std::shared_ptr<sdk::Scene> {
    if (url.at(0) != "lane.x3d")
      return {};
    auto xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <PointLight global="true" location="0 1 0" color=".1 0 1" attenuation="1 0 1" intensity=".5"/>
    <Shape><Appearance><Material/></Appearance><Sphere radius=".06"/></Shape>
   </Scene></X3D>)";
    return std::make_shared<sdk::Scene>(
        sdk::parseDocument(xml, sdk::Encoding::XML).scene);
  };
  for (bool spill : {false, true}) {
    std::string xml = R"(<X3D profile="Full" version="4.1"><Scene>
    <Inline DEF="UV" url='"lane.x3d"' description="Glow bowling" global="true">
      <MetadataFloat containerField="metadata" name="counts" reference="urn:pinsetter:gain" value="1200"/>
    </Inline>
    <Transform translation="2 0 0"><Shape><Appearance><Material/></Appearance>
     <Sphere radius=".06"/></Shape></Transform>
   </Scene></X3D>)";
    if (!spill)
      xml.replace(xml.find("true"), 4, "false");
    auto s = sdk::RuntimeSession::create(
        sdk::parseDocument(xml, sdk::Encoding::XML, "", {}, lane));
    auto tag =
        sdk::readField<x3d::core::SFNode>(*s->scene().defs.at("UV"), "metadata")
            .value();
    auto gain = sdk::readField<x3d::core::MFFloat>(*tag, "value").value().at(0);
    auto frame = s->fullSnapshot();
    if (frame.added.size() != 2)
      return 1;
    auto &feed = s->extractor();
    for (auto id : frame.added) {
      const auto p = feed.item(id).worldTransform.transformPoint({});
      float signal = 0;
      for (auto index : feed.lightsOf(id)) {
        const auto &source = feed.snapshotLights().at(index);
        signal += gain * source.intensity * source.color.b *
                  sdk::lightFalloff(source, p);
      }
      std::cout << "Shared " << spill << ", lane at " << p.x << " m, " << signal
                << " counts\n";
      if (!(std::abs(signal - (p.x == 0 ? 300 : spill ? 100 : 0)) < .001))
        return 2;
    }
  }
}
