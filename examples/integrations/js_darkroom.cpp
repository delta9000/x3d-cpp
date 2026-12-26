// Simulate an enlarger exposure on an irregular clock, starting well after
// zero.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <SpotLight DEF='Lamp' on='false'/>
    <Shape><Text DEF='Timer'/></Shape>
    <Script DEF='Shutter'>
      <field name='duration' type='SFTime' accessType='initializeOnly' value='3.125'/>
      <field name='lit' type='SFBool' accessType='outputOnly'/>
      <field name='readout' type='MFString' accessType='outputOnly'/>
      <![CDATA[ecmascript:
        var stop;
        function prepareEvents(now) {
          // Enrollment can precede the first frame. Start on that frame.
          if (stop === undefined) stop = Browser.currentTime + duration;
          lit = now < stop;
          var left = Math.max(0, stop * 1000 - Date.now());
          readout = new MFString(left + " ms");
        }
      ]]>
    </Script>
    <ROUTE fromNode='Shutter' fromField='lit' toNode='Lamp' toField='set_on'/>
    <ROUTE fromNode='Shutter' fromField='readout' toNode='Timer' toField='set_string'/>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  auto lab = sdk::RuntimeSession::create(std::move(doc), options);
  const auto &lamp = *lab->scene().defs.at("Lamp");
  const auto &timer = *lab->scene().defs.at("Timer");
  struct Sample {
    double seconds;
    int remaining;
  };
  for (auto [t, ms] :
       std::vector<Sample>{{25, 3125}, {28, 125}, {28.125, 0}, {40, 0}}) {
    lab->tick(t);
    const bool on = sdk::readField<bool>(lamp, "on").value();
    const auto lines =
        sdk::readField<std::vector<std::string>>(timer, "string").value();
    std::cout << t << " s, lamp " << on << ", "
              << (lines.empty() ? "blank" : lines.front()) << " left\n";
    if (on != (ms > 0) ||
        lines != std::vector<std::string>{std::to_string(ms) + " ms"})
      return 1;
  }
}
