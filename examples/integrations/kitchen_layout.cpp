// Keep a dishwasher selected while a kitchen planner rearranges its parts
// list. Estimate the horizontal drain run between the two cabinet centres.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto kitchen = R"(<X3D profile="Interchange" version="4.0"><Scene>
    <Group DEF="BaseUnits">
      <Transform DEF="Sink" translation="0.45 0.4 0">
        <Shape><Box size="0.9 0.8 0.6"/></Shape>
      </Transform>
      <Transform translation="1.2 0.4 0">
        <Shape><Box size="0.6 0.8 0.6"/></Shape>
      </Transform>
      <Transform translation="1.8 0.4 0">
        <Shape><Box size="0.6 0.8 0.6"/></Shape>
      </Transform>
    </Group>
  </Scene></X3D>)";
  auto plan = sdk::RuntimeSession::create(
      sdk::parseDocument(kitchen, sdk::Encoding::XML));
  plan->tick(0);
  auto &ctx = plan->context();
  auto *base = plan->scene().defs.at("BaseUnits").get();
  auto units = sdk::readField<x3d::core::MFNode>(*base, "children").value();
  if (units.size() != 3)
    throw std::runtime_error("expected sink, dishwasher and drawers");

  // The inspector saves printable addresses. Keep an ID for live selection.
  const auto address = [&](const sdk::X3DNode *unit) {
    return sdk::formatNodePath(plan->pathOf(unit).value());
  };
  const auto lookup = [&](const std::string &text) {
    std::string error;
    const auto path = sdk::parseNodePath(text, error);
    if (!path)
      throw std::runtime_error(error);
    return plan->findByPath(*path);
  };
  const auto sink = address(units[0].get()), old = address(units[1].get());
  const auto selected = ctx.idOf(units[1].get());
  if (sink != "Sink" || old != "/roots/0/children/1" ||
      lookup(old) != ctx.nodeById(selected))
    throw std::runtime_error("initial cabinet selection failed");

  // Move the sink to the bottom of the list without moving any plumbing.
  std::rotate(units.begin(), units.begin() + 1, units.end());
  if (ctx.writeField(base, "children", units) != sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not reorder base units");
  plan->tick(1);
  const auto *washer = ctx.nodeById(selected);
  if (washer != units[0].get() || lookup(old) != units[1].get() ||
      lookup(sink) != units[2].get())
    throw std::runtime_error("unexpected cabinet identity after reorder");
  const auto current = address(washer);
  if (current != "/roots/0/children/0" || lookup(current) != washer)
    throw std::runtime_error("could not refresh dishwasher address");

  const auto centre = [](const sdk::X3DNode *unit) {
    return sdk::readField<x3d::core::SFVec3f>(*unit, "translation").value().x;
  };
  const auto drain = centre(lookup(sink));
  const auto run = std::abs(centre(washer) - drain);
  const auto stale = std::abs(centre(lookup(old)) - drain);
  std::cout << sink << " to dishwasher " << current << " = " << run
            << " m\nOld address " << old << " now reaches drawers at " << stale
            << " m from sink\n";
  // Half the sink width plus half the appliance width, in metres.
  if (!(std::abs(run - 0.75f) < 0.001f && std::abs(stale - 1.35f) < 0.001f))
    throw std::runtime_error("drain run disagrees with cabinet widths");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Kitchen layout: " << error.what() << '\n';
  return 1;
}
