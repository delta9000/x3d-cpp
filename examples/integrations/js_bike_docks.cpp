// False-color a four-station bike-share map. Gray means a count is missing.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <utility>

namespace sdk = x3d::sdk;
using x3d::core::MFInt32;
using x3d::core::SFImage;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Appearance><PixelTexture DEF='Map'/></Appearance><Rectangle2D/></Shape>
    <Script DEF='Docks'>
      <field name='bikes' type='MFInt32' accessType='inputOnly'/>
      <field name='capacity' type='MFInt32' accessType='initializeOnly' value='8 5 4 6'/>
      <field name='bitmap' type='SFImage' accessType='outputOnly'/>
      <![CDATA[ecmascript:
        function bikes(counts) {
          if (counts.length !== capacity.length) return;
          var pixels = counts.map(function(n,i) {
            if (n < 0 || n > capacity[i]) return 0x808080;
            if (!n) return 0xff0000;
            return n === capacity[i] ? 0x0044ff : 0x00aa00;
          });
          bitmap = new SFImage(2, 2, 3, pixels);
        }
      ]]>
    </Script>
    <ROUTE fromNode='Docks' fromField='bitmap' toNode='Map' toField='set_image'/>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  auto network = sdk::RuntimeSession::create(std::move(doc), options);
  network->tick(0);
  int t = 0;
  const auto send = [&](const MFInt32 &counts) {
    auto script = network->scene().resolve("Docks");
    if (network->context().postEvent(script.get(), "bikes", counts) !=
        sdk::FieldWriteResult::Ok)
      return SFImage{};
    network->tick(++t);
    const auto image =
        sdk::readField<SFImage>(*network->scene().resolve("Map"), "image")
            .value();
    std::cout << counts.size() << " stations reported, " << image.data.size()
              << " RGB bytes";
    for (auto byte : image.data)
      std::cout << " " << int(byte);
    std::cout << '\n';
    return image;
  };
  const SFImage mixed{
      2, 2, 3, {255, 0, 0, 0, 68, 255, 0, 170, 0, 128, 128, 128}};
  const SFImage corrected{
      2, 2, 3, {128, 128, 128, 0, 170, 0, 0, 170, 0, 0, 68, 255}};
  if (send({0, 5, 1, -1}) != mixed || send({1, 2}) != mixed ||
      send({9, 4, 1, 6}) != corrected)
    return 1;
}
