// Predict the equivalent clear length of a 12 m strip of beacon lights.
// Model sea mist as a vertical contrast profile on each level of detail.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto cliff = R"(<X3D profile="Full" version="4.0"><Scene>
  <Viewpoint DEF="Boat" position="0 0 96"/>
  <Fog color="0 0 0" visibilityRange="150"/>
  <LOD DEF="Beacon" center="0 40 0" range="50 104" forceTransitions="true">
    <Shape><IndexedLineSet coordIndex="0 1 2 3 -1">
      <Coordinate point="0 34 0  0 38 0  0 42 0  0 46 0"/>
      <FogCoordinate containerField="fogCoord" depth="1 0.75 0.25"/>
    </IndexedLineSet></Shape>
    <Shape><IndexedLineSet coordIndex="0 1 2 -1">
      <Coordinate point="0 34 0  0 40 0  0 46 0"/>
      <FogCoordinate containerField="fogCoord" depth="1 0.5 0.25"/>
    </IndexedLineSet></Shape>
    <Shape><IndexedLineSet coordIndex="0 1 -1">
      <Coordinate point="0 34 0  0 46 0"/>
      <FogCoordinate containerField="fogCoord" depth="0.5"/>
    </IndexedLineSet></Shape>
  </LOD>
</Scene></X3D>)";

double clearLength(const sdk::MeshData &strip) {
  if (strip.topology != sdk::Topology::Lines || strip.indices.size() % 2 ||
      strip.fogDepths.size() != strip.positions.size())
    throw std::runtime_error("missing beacon spans or fog samples");
  // Contrast is 1 - depth. Integrate the linear blend along each span.
  double length = 0;
  for (std::size_t i = 0; i < strip.indices.size(); i += 2) {
    const auto a = strip.indices[i], b = strip.indices[i + 1];
    const auto dy = strip.positions.at(b).y - strip.positions.at(a).y;
    const auto mean = (strip.fogDepths.at(a) + strip.fogDepths.at(b)) / 2;
    length += std::abs(dy) * (1 - mean);
  }
  return length;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(cliff, sdk::Encoding::XML));
  auto *boat = session->scene().defs.at("Boat").get();
  const auto &beacon = *session->scene().defs.at("Beacon");
  int tick = 0;
  const auto sample = [&](float offshore, int level, double clear) {
    if (session->context().writeField(boat, "position",
                                      x3d::core::SFVec3f{0, 0, offshore}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("boat position rejected");
    session->tick(tick++);
    const auto frame = session->fullSnapshot();
    if (frame.added.size() != 1)
      throw std::runtime_error("expected a single beacon");
    const auto &mesh = session->extractor().item(frame.added.front()).mesh;
    if (!mesh || mesh->indices.size() != 2u * (3 - level))
      throw std::runtime_error("incorrect beacon detail");
    const auto selected = sdk::readField<int>(beacon, "level_changed").value();
    const double length = clearLength(*mesh);
    std::cout << offshore << " m offshore  " << std::hypot(offshore, 40.)
              << " m slant range  level " << selected
              << "  equivalent clear length " << length << " m\n";
    if (selected != level || !(std::abs(length - clear) < 1e-5))
      throw std::runtime_error("beacon contrast or level mismatch");
  };
  // A sudden move skips a range. Forced transitions take one level per tick.
  // The fine strip repeats 0.25 at the top, giving 0.5 + 2 + 3 clear metres.
  sample(96, 2, 6);
  sample(24, 1, 5.25);
  sample(24, 0, 5.5);
  // At 30 and 96 m offshore the slant ranges hit both thresholds exactly.
  sample(30, 1, 5.25);
  sample(96, 2, 6);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Cliff beacon failed: " << e.what() << '\n';
  return 1;
}
