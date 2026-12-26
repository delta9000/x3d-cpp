// Each gate adds two seconds if either hanging pole was touched. Compare
// a shared toggle with collecting the two contact reports separately.
#include "x3d/sdk.hpp"

#include <any>
#include <iostream>
#include <vector>
namespace sdk = x3d::sdk;

int main() {
  int hits = 0;
  std::vector<bool> messages;
  auto race = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.1"><Scene>
      <BooleanFilter DEF="Port"/>
      <BooleanFilter DEF="Starboard"/>
      <BooleanToggle DEF="Flag" toggle="false"/>
      <ROUTE fromNode="Port" fromField="inputTrue" toNode="Flag" toField="set_boolean"/>
      <ROUTE fromNode="Starboard" fromField="inputTrue" toNode="Flag" toField="set_boolean"/>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  auto &ctx = race->context();
  const auto &defs = race->scene().defs;
  const auto flag = defs.at("Flag");
  ctx.observe(flag.get(), "toggle", [&](const auto &event) {
    messages.push_back(std::any_cast<bool>(event.value));
  });
  for (auto pole : {"Port", "Starboard"})
    ctx.observe(defs.at(pole).get(), "inputTrue",
                [&](const auto &) { ++hits; });

  int penalty = 0, byChanges = 0, contacts = 0;
  struct Gate {
    bool port, starboard;
  };
  const Gate run[] = {
      {false, true}, {false, false}, {true, true}, {true, false}};
  int gate = 0;
  for (auto pass : run) {
    const bool old = sdk::readField<bool>(*flag, "toggle").value();
    hits = 0;
    if (ctx.postEvent(defs.at("Port").get(), "set_boolean", pass.port) !=
            sdk::FieldWriteResult::Ok ||
        ctx.postEvent(defs.at("Starboard").get(), "set_boolean",
                      pass.starboard) != sdk::FieldWriteResult::Ok)
      return 1;
    race->tick(++gate);
    const bool raised = sdk::readField<bool>(*flag, "toggle").value();
    if (hits != pass.port + pass.starboard || raised != (old != (hits == 1)))
      return 1;
    contacts += hits;
    penalty += hits ? 2 : 0;
    byChanges += old != raised ? 2 : 0;
  }
  std::cout << contacts << " contacts, " << penalty << " penalty seconds, "
            << byChanges << " s using flag changes alone\n";
  return !(contacts == 4 && penalty == 6 && byChanges == 4 &&
           messages == std::vector<bool>{true, true, false});
}
