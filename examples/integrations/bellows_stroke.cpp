// Recover the air displaced by a two-stage bellows in a glassworks animation.
#include "DisPdu.hpp"
#include "x3d/sdk.hpp"
#include <cstddef>
#include <iostream>
#include <memory>
#include <variant>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;

int main() {
  constexpr auto model = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform DEF="Bellows" networkMode="networkWriter" writeInterval=".5"
      articulationParameterCount="2" articulationParameterArray=".25 .125"
      articulationParameterDesignatorArray="0 0" articulationParameterChangeIndicatorArray="19 255"
      articulationParameterIdPartAttachedToArray="0 1" articulationParameterTypeArray="33 65">
      <MetadataFloat DEF="Faces" containerField="metadata" name="area_m2" reference="urn:bellows:sections" value=".5 .25"/>
    </EspduTransform>
  </Scene></X3D>)";
  auto log = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = log;
  auto animation = sdk::RuntimeSession::create(
      sdk::parseDocument(model, sdk::Encoding::XML), options);
  auto &defs = animation->scene().defs;
  const auto areas =
      sdk::readField<x3d::core::MFFloat>(*defs.at("Faces"), "value").value();
  animation->tick(0);
  if (animation->context().writeField(defs.at("Bellows").get(),
                                      "set_articulationParameterValue1",
                                      .03125f) != sdk::FieldWriteResult::Ok)
    return 1;
  animation->tick(.5);
  const auto &history = log->sent({});
  const auto &open =
      std::get<dis::EntityStatePdu>(history.at(1).body).articulation;
  const auto &closed =
      std::get<dis::EntityStatePdu>(history.at(2).body).articulation;
  if (open.size() != 2 || closed.size() != 2)
    return 2;
  double litres = 0;
  for (std::size_t i = 0; i < closed.size(); ++i) {
    const auto &part = closed[i];
    if (part.designator != 0 || part.type != (i == 0 ? 33 : 65) ||
        part.attachedTo != static_cast<int>(i))
      return 3;
    if (part.changeIndicator != open[i].changeIndicator)
      litres += 1000 * areas.at(i) * (open[i].value() - part.value());
  }
  std::cout << "Second fold " << open[1].changeIndicator << " to "
            << closed[1].changeIndicator << ", " << litres << " L expelled\n";
  return open[1].changeIndicator != 255 || closed[1].changeIndicator != 0 ||
         closed[0] != open[0] || litres != 23.4375;
}
