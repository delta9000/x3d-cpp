// Find the white rook's reachable squares from a1, ignoring check.
// Treat each piece as a cylinder and scan the two outgoing lanes.
#include "x3d/session.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
// Files increase along X and ranks along Z. A square is 50 mm wide.
// Name each geometry for its occupied square. The pawn on d2 is off both lanes.
constexpr auto board = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform scale=".05 .05 .05">
    <Group DEF="Pieces">
      <Shape><Cylinder DEF="a1" radius=".4" height="1.2"/></Shape>
      <Transform translation="2 0 0"><Shape><Cylinder DEF="c1" radius=".3" height="1"/></Shape></Transform>
      <Transform translation="4 0 0"><Shape><Cylinder DEF="e1" radius=".3" height="1"/></Shape></Transform>
      <Transform translation="7 0 0"><Shape><Cylinder DEF="h1" radius=".4" height="1.2"/></Shape></Transform>
      <Transform translation="0 0 1"><Shape><Cylinder DEF="a2" radius=".3" height="1"/></Shape></Transform>
      <Transform translation="0 0 5"><Shape><Cylinder DEF="a6" radius=".3" height="1"/></Shape></Transform>
      <Transform translation="3 0 1"><Shape><Cylinder DEF="d2" radius=".3" height="1"/></Shape></Transform>
    </Group>
    <Transform translation="4 0 0">
      <PrimitivePickSensor DEF="East" sortOrder="ALL_SORTED" intersectionType="GEOMETRY">
        <Box containerField="pickingGeometry" size="7 1 .8"/>
        <Group USE="Pieces" containerField="pickTarget"/>
      </PrimitivePickSensor>
    </Transform>
    <Transform translation="0 0 4">
      <PrimitivePickSensor DEF="North" sortOrder="ALL_SORTED" intersectionType="GEOMETRY">
        <Box containerField="pickingGeometry" size=".8 1 7"/>
        <Group USE="Pieces" containerField="pickTarget"/>
      </PrimitivePickSensor>
    </Transform>
  </Transform>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(board, sdk::Encoding::XML));
  session->tick(0);
  const auto scan = [&](const char *lane) {
    const auto sensor = session->scene().defs.at(lane);
    const auto hits =
        sdk::readField<x3d::core::MFNode>(*sensor, "pickedGeometry").value();
    std::vector<std::string> squares;
    std::cout << lane << " from box centre";
    for (const auto &hit : hits) {
      squares.push_back(
          sdk::formatNodePath(session->pathOf(hit.get()).value()));
      std::cout << ' ' << squares.back();
    }
    std::cout << '\n';
    return squares;
  };
  auto east = scan("East"), north = scan("North");
  if (east != std::vector<std::string>{"e1", "c1", "h1"} ||
      north != std::vector<std::string>{"a6", "a2"})
    throw std::runtime_error("unexpected lane occupancy or sort order");

  // ALL_SORTED starts at the box centre. From a1, square names increase in
  // travel order on either lane. Stop before an ally or capture the first foe.
  const auto reach = [](std::vector<std::string> &lane, bool alongFile) {
    std::ranges::sort(lane);
    const auto &blocker = lane.front();
    const bool friendly = blocker == "a2" || blocker == "e1";
    std::vector<std::string> moves;
    for (std::string square = "a1";;) {
      ++square[alongFile ? 1 : 0];
      if (square == blocker)
        break;
      moves.push_back(square);
    }
    if (!friendly)
      moves.push_back(blocker);
    std::cout << "First piece " << blocker
              << (friendly ? " blocks" : " capturable") << ", " << moves.size()
              << " reachable squares\n";
    return moves;
  };
  if (reach(east, false) != std::vector<std::string>{"b1", "c1"} ||
      !reach(north, true).empty())
    throw std::runtime_error("rook crossed a blocker or missed a capture");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Rook scan: " << error.what() << '\n';
  return 1;
}
