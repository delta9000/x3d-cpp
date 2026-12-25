// Replenish a pick face as its outgoing pallet moves to the loading dock.
// Each single-pallet bay is a Transform whose children are the stored loads.
#include "x3d/session.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto aisle = R"(<X3D profile="Interchange" version="4.0"><Scene>
  <Transform DEF="Reserve" translation="-12 0.5 0">
    <Shape DEF="P102"><Box size="1.2 1 0.8"/></Shape>
  </Transform>
  <Transform DEF="Pick" translation="-6 0.5 0">
    <Shape DEF="P101"><Box size="1.2 1 0.8"/></Shape>
  </Transform>
  <Transform DEF="Dock" translation="0 0.5 0"/>
</Scene></X3D>)";

struct Occupied {
  std::size_t edit;
};

// Moves append. The insertion index counts pallets already in the bay,
// including those put there by earlier steps of this same transaction.
void onePerBay(const sdk::SceneEditStep &step) {
  if (step.placed && step.slot.index != 0)
    throw Occupied{step.edit};
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(aisle, sdk::Encoding::XML));
  session->tick(0);
  const auto &defs = session->scene().defs;
  const auto outgoing = defs.at("P101"), refill = defs.at("P102");
  const auto pick = defs.at("Pick"), dock = defs.at("Dock");
  auto &ctx = session->context();
  const auto id101 = ctx.idOf(outgoing), id102 = ctx.idOf(refill);

  // Structural edits can change render item IDs. Match the two loads by node.
  const auto inventory = [&](const char *state, float x101, float x102) {
    const auto frame = session->fullSnapshot();
    if (frame.added.size() != 2 || ctx.idOf(outgoing) != id101 ||
        ctx.idOf(refill) != id102)
      throw std::runtime_error("pallet count or identity changed");
    const auto position = [&](const sdk::X3DNode *pallet) {
      for (auto id : frame.added) {
        const auto &item = session->extractor().item(id);
        if (!item.path.empty() && item.path.back() == pallet)
          return item.worldTransform.transformPoint({}).x;
      }
      throw std::runtime_error("pallet missing from render feed");
    };
    const auto a = position(outgoing.get()), b = position(refill.get());
    std::cout << state << "  P101 at " << a << " m, P102 at " << b << " m\n";
    if (!(std::abs(a - x101) < 0.001f && std::abs(b - x102) < 0.001f))
      throw std::runtime_error("pallet in the wrong bay");
  };
  inventory("Before dispatch", -6, -12);

  // A bad order sends both pallets to the same dock. Refusing the second
  // move must also undo the first, leaving both loads at their old addresses.
  using Edit = sdk::SceneEdit;
  std::array orders{Edit{Edit::Kind::Move, outgoing, dock},
                    Edit{Edit::Kind::Move, refill, dock}};
  const auto revision = ctx.sceneTopologyRevision();
  try {
    session->editScene(orders, onePerBay);
    throw std::runtime_error("accepted a double booking");
  } catch (const Occupied &conflict) {
    if (conflict.edit != 1 || ctx.sceneTopologyRevision() != revision)
      throw std::runtime_error("incorrect refusal or incomplete rollback");
  }
  session->tick(1);
  inventory("Dock conflict", -6, -12);

  // The first move frees the pick face for the second.
  orders[1].into = pick;
  const auto slots = session->editScene(orders, onePerBay);
  if (slots.size() != 2 || slots[0].parent != dock || slots[1].parent != pick)
    throw std::runtime_error("dispatch receipt does not match the order");
  session->tick(2);
  inventory("Dispatched", 0, -6);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Warehouse transfer failed: " << error.what() << '\n';
  return 1;
} catch (const Occupied &conflict) {
  std::cerr << "Unexpected bay conflict on move " << conflict.edit + 1 << '\n';
  return 1;
}
