// Check a pencilled crossing without discarding a half-solved clue.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;

int main() {
  auto game = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <StringSensor DEF="Across" description="1 across, dark bird" enabled="true"/>
    <StringSensor DEF="Down" description="2 down, ocean swell" enabled="false"/>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto across = game->scene().defs.at("Across");
  const auto down = game->scene().defs.at("Down");
  auto &ctx = game->context();
  auto type = [&](const std::string &letters, int frame, bool submit) {
    for (char c : letters) {
      ctx.keys().pushCharacter(std::string(1, c), true);
      ctx.keys().pushCharacter(std::string(1, c), false);
    }
    if (submit)
      ctx.keys().pushTerminator();
    game->tick(frame);
  };
  type("RA", 1, false);
  if (ctx.postEvent(down.get(), "set_enabled", true) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  type("WAVE", 2, true);
  if (sdk::readField<bool>(*across, "enabled") != false ||
      sdk::readField<std::string>(*across, "enteredText") != "RA" ||
      sdk::readField<std::string>(*across, "finalText") != "")
    return 2;

  // Returning to 1 across resumes the pencil marks from the first visit.
  if (ctx.postEvent(across.get(), "set_enabled", true) !=
      sdk::FieldWriteResult::Ok)
    return 3;
  type("VEN", 3, true);
  const auto bird = sdk::readField<std::string>(*across, "finalText").value();
  const auto swell = sdk::readField<std::string>(*down, "finalText").value();
  if (bird != "RAVEN" || swell != "WAVE" || bird[2] != swell[2] ||
      sdk::readField<bool>(*down, "enabled") != false)
    return 4;
  std::cout << bird << " crosses " << swell << " at " << bird[2] << ", "
            << bird.size() + swell.size() - 1 << " squares filled\n";
}
