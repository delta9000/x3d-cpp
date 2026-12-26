// Award a hide-and-seek bonus only for an uninterrupted stay in the
// hideout while a round is live.
#include "x3d/sdk.hpp"
#include <iostream>
namespace sdk = x3d::sdk;
int main() {
  auto game =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <Viewpoint position="0 0 0"/>
 <ProximitySensor DEF="Tent" enabled="false" size="2 2 2">
  <MetadataInteger containerField="metadata" name="goal" reference="urn:hideout:seconds" value="3"/>
 </ProximitySensor>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto tent = game->scene().defs.at("Tent");
  auto tag = sdk::readField<x3d::core::SFNode>(*tent, "metadata").value();
  int goal = sdk::readField<x3d::core::MFInt32>(*tag, "value").value().at(0);
  game->tick(0);
  if (sdk::readField<bool>(*tent, "isActive").value())
    return 1;
  int bonuses = 0;
  for (int start : {5, 10}) {
    auto &ctx = game->context();
    if (ctx.writeField(tent.get(), "enabled", true) !=
        sdk::FieldWriteResult::Ok)
      return 2;
    game->tick(start);
    if (!sdk::readField<bool>(*tent, "isActive").value())
      return 3;
    if (start == 5) {
      // A referee ends the first round with the viewer still inside.
      if (ctx.writeField(tent.get(), "enabled", false) !=
          sdk::FieldWriteResult::Ok)
        return 4;
      game->tick(7);
    } else {
      // The next round ends with a 2 m walk over 6 s, leaving at 13 s.
      if (!ctx.setViewerWorldPose(sdk::Mat4::translation({2, 0, 0})))
        return 5;
      game->tick(16);
    }
    double entered = sdk::readField<double>(*tent, "enterTime").value();
    double stay = sdk::readField<double>(*tent, "exitTime").value() - entered;
    if (sdk::readField<bool>(*tent, "isActive").value() || entered != start ||
        stay != (start == 5 ? 2 : 3))
      return 6;
    bonuses += stay >= goal;
    std::cout << "Round at " << entered << " s, stay " << stay << " s, bonuses "
              << bonuses << "\n";
  }
  return bonuses != 1;
}
