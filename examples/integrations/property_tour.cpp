// Offer apartment panoramas at the doorstep. A maintenance viewpoint in
// the same proximity box must stay out of the public tour.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace {
constexpr auto house = R"(<X3D profile="Full" version="4.0"><Scene>
  <NavigationInfo transitionType='"TELEPORT"'/>
  <Viewpoint DEF="Gate" description="Front gate" position="0 1.6 0"/>
  <Viewpoint DEF="Door" description="Doorstep" position="3 1.6 -4"/>
  <Transform translation="6 0 -4">
    <ViewpointGroup description="Apartment" center="0 1.6 0" size="6 3 10">
      <ViewpointGroup description="Maintenance" displayed="false">
        <Viewpoint DEF="Meter" description="Gas meter" position="-2 1.6 1"/>
      </ViewpointGroup>
      <Viewpoint DEF="Lounge" description="Living room" position="0 1.6 -4"/>
      <Viewpoint DEF="Patio" description="Patio" position="3 1.6 0"/>
    </ViewpointGroup>
  </Transform>
</Scene></X3D>)";

std::vector<sdk::ViewpointDesc> menu(sdk::X3DExecutionContext &ctx) {
  auto stops = ctx.viewpoints();
  std::erase_if(stops, [](const auto &view) { return !view.listed; });
  return stops;
}
} // namespace

int main() try {
  auto tour = sdk::RuntimeSession::create(sdk::parseDocument(house));
  auto &ctx = tour->context();
  tour->tick(0);
  auto gate = menu(ctx);
  if (gate.size() != 2 || !gate.front().bound ||
      gate.back().description != "Doorstep")
    throw std::runtime_error("apartment advertised from the street");

  double time = 0, route = 0;
  auto visit = [&](const sdk::ViewpointDesc &stop) {
    auto *target = ctx.nodeById(stop.id);
    const auto from = ctx.cameraWorldPosition();
    if (!stop.listed || !target || !ctx.postViewpointSelection(target))
      throw std::runtime_error("invalid menu selection");
    tour->tick(++time);
    const auto to = ctx.cameraWorldPosition();
    const auto leg = std::hypot(to.x - from.x, to.z - from.z);
    if (ctx.boundViewpoint() != target || !(std::abs(leg - 5) < 0.001))
      throw std::runtime_error("unexpected panorama or spacing");
    route += leg;
    std::cout << stop.description << " at (" << to.x << ", " << to.z << ") m, "
              << leg << " m from previous stop\n";
  };
  visit(gate.back());

  // x = 3 is exactly on the translated group's west face.
  const auto rooms = menu(ctx);
  if (rooms.size() != 4 || rooms[2].description != "Living room" ||
      rooms[3].description != "Patio" || rooms[2].groups.size() != 1 ||
      !rooms[2].groups.front().inRange)
    throw std::runtime_error("wrong choices at apartment threshold");

  // Audit the native step on a separate session. It considers all usable
  // stops, even a viewpoint hidden by a nested group.
  auto audit = sdk::RuntimeSession::create(sdk::parseDocument(house));
  auto &probe = audit->context();
  using Step = sdk::X3DExecutionContext::ViewpointStep;
  audit->tick(0);
  for (int i = 1; i <= 2; ++i) {
    if (!probe.stepViewpoint(Step::Next))
      throw std::runtime_error("cannot step through viewpoints");
    audit->tick(i);
  }
  const auto all = probe.viewpoints();
  if (all.size() != 5 || !all[2].bound || !all[2].usable || all[2].listed ||
      all[2].description != "Gas meter" || all[2].groups.size() != 2 ||
      all[2].groups.back().displayed)
    throw std::runtime_error("unexpected maintenance view eligibility");

  visit(rooms[2]);
  visit(menu(ctx).at(3));
  if (!(std::abs(route - 15) < 0.001) || menu(ctx).size() != 4)
    throw std::runtime_error("incomplete tour");
  std::cout << "Public route " << route << " m, " << gate.size() << " to "
            << rooms.size() << " choices, skipped " << all[2].description
            << '\n';
  return 0;
} catch (const std::exception &error) {
  std::cerr << error.what() << '\n';
  return 1;
}
