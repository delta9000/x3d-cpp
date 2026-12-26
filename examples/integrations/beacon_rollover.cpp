// Recover the delay on a harbour clock beacon across the top of the hour.
#include "DisPdu.hpp"
#include "DisSystem.hpp"
#include "x3d/nodes/SignalPdu.hpp"
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <memory>

namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
int main() {
  constexpr auto log = R"(<X3D profile="Full" version="4.1"><Scene>
    <SignalPdu DEF="Dial" networkMode="networkReader" port="5012" radioID="3"
        readInterval="0.125" rtpHeaderExpected="true" whichGeometry="0"/>
    <SignalPdu DEF="Reserve" networkMode="networkReader" port="5012" radioID="3"
        readInterval="0.125" rtpHeaderExpected="true" enabled="false" visible="false"
        bboxDisplay="true" bboxCenter="3 1 0" bboxSize="2 1 0.1"/>
  </Scene></X3D>)";
  auto tape = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = tape;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(log, sdk::Encoding::XML), options);
  const auto &defs = session->scene().defs;
  const auto &dial =
      dynamic_cast<const x3d::nodes::SignalPdu &>(*defs.at("Dial"));
  session->tick(3599.5);
  session->fullSnapshot();
  const auto plan = session->extractor().boundingBoxDisplays();
  const auto faces = session->extractor().disPduVisuals();
  if (plan.size() != 1 || plan[0].center.x != 3 || plan[0].size.x != 2 ||
      faces.size() != 1 || faces[0].whichGeometry != 0)
    return 1;
  dis::Endpoint clock;
  clock.port = 5012;
  dis::SignalPdu beat;
  beat.radioId = 3;
  const auto replay = [&](double stamp, double arrival, bool header) {
    tape->inject(clock,
                 {.timestamp = x3d::runtime::DisSystem::disTimestamp(stamp),
                  .body = beat},
                 header);
    session->tick(arrival);
    const double ms = (arrival - dial.getTimestamp()) * 1000;
    std::cout << "Delay " << ms << " ms, RTP header "
              << dial.getIsRtpHeaderHeard() << '\n';
    return dial.getIsActive() && dial.getIsRtpHeaderHeard() == header &&
           std::abs(ms - 250) < 0.002;
  };
  return !replay(3599.875, 3600.125, true) ||
         !replay(3600.125, 3600.375, false) ||
         sdk::readField<bool>(*defs.at("Reserve"), "isActive") != false;
}
