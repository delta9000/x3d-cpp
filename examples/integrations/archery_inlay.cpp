// Review a new annular scoring band before replacing the original target
// insert.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
#include <numbers>
#include <utility>

namespace sdk = x3d::sdk;
int main() {
  auto board = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <Shape DEF="Band"><Disk2D DEF="Old" innerRadius=".04" outerRadius=".08"/></Shape>
    </Scene></X3D>)",
      sdk::Encoding::XML));
  const auto band = board->scene().defs.at("Band");
  const auto previous = board->scene().defs.at("Old");
  const auto revised =
      board->createNodes(R"(<Disk2D innerRadius=".05" outerRadius=".10"/>)")
          .at(0);
  const auto area = [&] {
    auto ring = board->childNodes(band.get(), "geometry").at(0);
    const auto inner = sdk::readField<float>(*ring, "innerRadius").value();
    const auto outer = sdk::readField<float>(*ring, "outerRadius").value();
    return 10000 * std::numbers::pi * (outer * outer - inner * inner);
  };
  using Edit = sdk::SceneEdit;
  std::array edits{Edit{Edit::Kind::Insert, revised, band},
                   Edit{Edit::Kind::Remove, previous}};
  try {
    board->checkEdits(edits);
    return 1;
  } catch (const sdk::SceneEditError &e) {
    if (e.kind != sdk::SceneEditError::Kind::Occupied || e.edit != 0)
      return 1;
  }
  // Even a preview must free the sole geometry slot first.
  const auto oldID = board->idOf(previous);
  const auto baseline = area();
  std::swap(edits[0], edits[1]);
  board->checkEdits(edits);
  const bool preallocated = bool(board->idOf(revised));
  std::cout << "Detached candidate has shared ID " << preallocated << "\n";
  if (area() != baseline || board->idOf(revised.get()))
    return 1;
  board->editScene(edits);
  const auto expanded = area();
  std::cout << "Scoring area " << baseline << " to " << expanded << " cm^2\n";
  return !(std::abs(baseline - 150.796) < .001 &&
           std::abs(expanded - 235.619) < .001 && oldID &&
           !board->nodeById(oldID) && board->idOf(revised.get()));
}
