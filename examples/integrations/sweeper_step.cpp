// A floor sweeper runs over a cable guard but stops at a raised kerb.
// Compare its rigid nose with a model that climbs a 51 mm step.
#include "AvatarSweep.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <optional>
namespace sdk = x3d::sdk;
namespace rt = x3d::runtime;

int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform translation="0 2 0">
      <Transform translation="1.1 .025 0"><Shape DEF="Guard"><Box size=".2 .05 1"/></Shape></Transform>
      <Transform translation="3.1 .15 0"><Shape DEF="Kerb"><Box size=".2 .3 1"/></Shape></Transform>
    </Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  session->tick(0);
  auto &ctx = session->context();
  rt::AvatarSweep nose{{{0, 2.2f, 0}, {1, 0, 0}}, 4, .2f, std::nullopt};
  const auto flat = ctx.collideAvatar(nose);
  // Step planes are in world coordinates. The platform is two metres up.
  nose.step = rt::AvatarStepPlane{{0, 1, 0}, 2.051f};
  const auto climb = ctx.collideAvatar(nose);
  if (!flat.hit || !climb.hit || flat.budgetExceeded || climb.budgetExceeded)
    return 1;
  std::cout << "Rigid nose " << flat.distance << " m, climbing nose "
            << climb.distance << " m, extra travel "
            << climb.distance - flat.distance << " m\n";
  const auto &defs = session->scene().defs;
  // Tangency to the top corner comes before contact with the vertical face.
  if (flat.node != defs.at("Guard").get() ||
      climb.node != defs.at("Kerb").get() ||
      !(std::abs(flat.distance - (1 - std::sqrt(.2 * .2 - .15 * .15))) <
            .0001 &&
        std::abs(climb.distance - 2.8) < .0001))
    return 1;
  // At nominal contact, world transform rounding can change the answer.
  nose.step->height = 2.05f;
  auto equal = ctx.collideAvatar(nose);
  std::cout << "50 mm limit stops after " << equal.distance << " m\n";
  if (!equal.hit || (equal.node != flat.node && equal.node != climb.node))
    return 1;
  nose.step->height = 2.049f;
  auto lower = ctx.collideAvatar(nose);
  std::cout << "49 mm limit stops after " << lower.distance << " m\n";
  return !(lower.hit && lower.node == flat.node &&
           std::abs(flat.distance - lower.distance) < .0001);
}
