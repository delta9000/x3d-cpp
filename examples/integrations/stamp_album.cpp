// A collector taps a stamp to open its album card, or its star to mark
// a favourite without leaving the grid. All requests stay in memory.
#include "x3d/sdk.hpp"
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  int opens = 0;
  sdk::SessionOptions opts;
  opts.interaction.pointingSensors = true;
  opts.interaction.anchors = true;
  opts.anchorActivationHandler = [&](const sdk::AnchorActivation &a) {
    if (a.description == "Album card")
      ++opens;
  };
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Anchor DEF="Card" description="Album card" url='"memory:stamp"'>
      <TouchSensor DEF="Log" enabled="true" description="Log opens"/>
      <Shape><Box size="2 2 .02"/></Shape>
      <Transform translation=".7 .7 .05">
        <TouchSensor DEF="Star" description="Mark favourite"/>
        <Shape><Sphere radius=".15"/></Shape>
      </Transform>
    </Anchor>
    <BooleanTrigger DEF="Tap"/>
    <BooleanToggle DEF="Saved" toggle="false"/>
    <ROUTE fromNode="Star" fromField="touchTime" toNode="Tap" toField="set_triggerTime"/>
    <ROUTE fromNode="Tap" fromField="triggerTrue" toNode="Saved" toField="set_boolean"/>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      opts);
  auto &ctx = session->context();
  auto &defs = session->scene().defs;
  session->tick(0);
  ctx.setPointerPresent(true);
  double t = 0;
  auto tap = [&](float xy, const char *sensor, bool saved, int expectedOpens) {
    const sdk::Ray ray{{xy, xy, 2}, {0, 0, -1}};
    auto targets = session->interactionTargets(ctx.pick(ray));
    if (targets.anchor != defs.at("Card").get() ||
        targets.sensors.size() != 1 ||
        targets.sensors[0] != defs.at(sensor).get())
      return false;
    ctx.setPointer(ray);
    for (bool down : {true, false}) {
      ctx.setPointerButton(down);
      session->tick(t += .25);
    }
    bool favorite = sdk::readField<bool>(*defs.at("Saved"), "toggle").value();
    auto time = sdk::readField<double>(*defs.at(sensor), "touchTime").value();
    std::cout << sensor << " at " << time << " s, saved " << favorite << ", "
              << opens << " opens\n";
    return time == t && favorite == saved && opens == expectedOpens;
  };
  return !tap(.7f, "Star", true, 0) || !tap(0, "Log", true, 1) ||
         !tap(.7f, "Star", false, 1);
}
