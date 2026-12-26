// Compare tail lights on two independently loaded night kites. The second
// pilot joins two seconds late. Count shared one-second lit slots per pass.
#include "x3d/sdk.hpp"

#include <iostream>
#include <string>
namespace sdk = x3d::sdk;

int main() {
  auto launch = [](const std::string &version, int start, double joined) {
    const std::string scene = "<X3D profile='Full' version='" + version +
                              "'><Scene><TimeSensor DEF='Beat' startTime='" +
                              std::to_string(start) +
                              R"(' cycleInterval='8' loop='true'/>
        <BooleanSequencer DEF='Flash' key='0 .25' keyValue='true false'/>
        <PointLight DEF='Tail' on='false'/>
        <ROUTE fromNode='Beat' fromField='fraction_changed' toNode='Flash' toField='set_fraction'/>
        <ROUTE fromNode='Flash' fromField='value_changed' toNode='Tail' toField='set_on'/>
      </Scene></X3D>)";
    auto kite = sdk::RuntimeSession::create(
        sdk::parseDocument(scene, sdk::Encoding::XML));
    kite->tick(joined);
    return kite;
  };
  auto together = [&](const std::string &version, int start) {
    auto lead = launch(version, start, 0.);
    auto wing = launch(version, start, 2.);
    int common = 0, apart = 0;
    for (double t = 8.5; t < 16; t += 1) {
      auto lit = [t](auto &kite) {
        kite->tick(t);
        return sdk::readField<bool>(*kite->scene().defs.at("Tail"), "on")
            .value();
      };
      const bool left = lit(lead), right = lit(wing);
      common += left && right;
      apart += left != right;
    }
    std::cout << "X3D " << version << ", scheduled " << start << " s, shared "
              << common << " s, unmatched " << apart << " s\n";
    return common == 2 && apart == 0 ? 1 : common == 0 && apart == 4 ? 0 : -1;
  };
  // Future scheduling gives both pilots time to join before the first flash.
  return !(together("4.0", 0) == 1 && together("4.1", 0) == 0 &&
           together("4.1", 8) == 1);
}
