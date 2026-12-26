// Compare centreline routing with a round mobility-device envelope at a
// doorway. This synthetic layout tests a geometric model, not accessibility
// compliance.
#include "AvatarSweep.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <optional>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto corridor = R"(<X3D profile="Immersive" version="4.0"><Scene>
  <Transform translation="-0.95 1 0">
    <Shape DEF="Partition"><Box size="1 2 0.2"/></Shape>
  </Transform>
  <Transform translation="0.95 1 0"><Shape USE="Partition"/></Transform>
</Scene></X3D>)";
}

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(corridor, sdk::Encoding::XML));
  auto &ctx = session->context();
  session->tick(0);
  constexpr float radius = 0.35f;
  std::cout << "offset_m,side_margin_m,unobstructed_travel_m\n";
  for (float offset : {-0.2f, -0.099f, 0.f, 0.099f, 0.101f, 0.2f}) {
    const sdk::Ray route{{offset, 0.65f, 2}, {0, 0, -1}};
    const x3d::runtime::AvatarSweep sweep{route, 4, radius, std::nullopt};
    if (ctx.collide(route, sweep.travel).hit)
      throw std::runtime_error("centreline should miss both partitions");

    // The opening spans x = [-0.45, 0.45]. The nearest inside corner is
    // 1.9 m down the path. Tangency there gives the first contact distance.
    const double gap = 0.45 - std::abs(offset);
    const auto hit = ctx.collideAvatar(sweep);
    if (hit.budgetExceeded || hit.hit != (gap < radius))
      throw std::runtime_error("doorway contact disagrees with side margin");
    std::cout << offset << ',' << gap - radius << ','
              << (hit.hit ? hit.distance : sweep.travel) << '\n';
    if (!hit.hit)
      continue;
    const double contact = 1.9 - std::sqrt(radius * radius - gap * gap);
    if (!(std::abs(hit.distance - contact) < 1e-4 &&
          std::abs(hit.point.x - std::copysign(0.45, offset)) < 1e-4))
      throw std::runtime_error("wrong distance or partition at contact");

    // For zero travel the same distance field means surface separation.
    const auto rest = ctx.collideAvatar(
        {{{offset, 0.65f, 0}, route.direction}, 0, radius, std::nullopt});
    if (!rest.hit || !(std::abs(rest.distance - gap) < 1e-4))
      throw std::runtime_error("unexpected stationary clearance");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Doorway survey failed: " << e.what() << '\n';
  return 1;
}
