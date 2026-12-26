// Preview the film under a packaging press as a rotary encoder rolls over.
// Each turn advances the artwork by 128 mm. The window shows one repeat.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
double feed(bool countTurns) {
  constexpr auto press = R"(<X3D profile="Full" version="4.0"><Scene>
    <TexCoordChaser2D DEF="Feed" duration=".5"
      initialValue=".9375 0  1.9375 0  1.9375 1  .9375 1"
      initialDestination=".9375 0  1.9375 0  1.9375 1  .9375 1"/>
    <Shape>
      <Appearance><PixelTexture image="2 1 1 0x00 0xff" repeatS="true"/></Appearance>
      <IndexedFaceSet coordIndex="0 1 2 3 -1">
        <Coordinate point="0 0 0  .128 0 0  .128 .08 0  0 .08 0"/>
        <TextureCoordinate DEF="Film" point=".9375 0  1.9375 0  1.9375 1  .9375 1"/>
      </IndexedFaceSet>
    </Shape>
    <ROUTE fromNode="Feed" fromField="value_changed" toNode="Film" toField="set_point"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(press, sdk::Encoding::XML));
  const auto drive = session->scene().defs.at("Feed");
  session->tick(0);
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing film");
  const auto id = frame.added.front();

  // The encoder went from 120 mm to 8 mm while moving forward.
  const float u = 8.f / 128 + (countTurns ? 1 : 0);
  const x3d::core::MFVec2f next{{u, 0}, {u + 1, 0}, {u + 1, 1}, {u, 1}};
  if (session->context().postEvent(drive.get(), "set_destination", next) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("film advance rejected");

  // Reference positions at quarter intervals of a half-cosine move.
  const double quarter = (2 - std::sqrt(2.)) / 4;
  const double travel[] = {0, quarter, .5, 1 - quarter, 1};
  double halfway = 0;
  for (int i = 0; i <= 4; ++i) {
    session->tick(1 + i * .125);
    const auto changes = session->delta();
    if (changes.truncated || (i && changes.updatedGeometry.size() != 1))
      throw std::runtime_error("missing coordinate update");
    const auto &item = session->extractor().item(id);
    if (!item.mesh || !item.material.textures.at(0).repeatS)
      throw std::runtime_error("missing repeated artwork");
    const auto &uv = item.mesh->texcoords;
    if (uv.empty())
      throw std::runtime_error("no texture coordinates");
    const auto [left, right] = std::minmax_element(
        uv.begin(), uv.end(), [](auto a, auto b) { return a.x < b.x; });
    const double advance = left->x * 128. - 120;
    if (!(std::abs(right->x - left->x - 1) < 1e-6 &&
          std::abs(advance - travel[i] * (countTurns ? 16 : -112)) < 1e-4) ||
        sdk::readField<bool>(*drive, "isActive").value() != (i < 4))
      throw std::runtime_error("unexpected print pitch, feed or timing");
    if (i == 2)
      halfway = advance;
    if (i == 4 && std::fmod(left->x * 128., 128.) != 8)
      throw std::runtime_error("artwork stopped off register");
    std::cout << (countTurns ? "Continuous" : "Wrapped") << " at " << i * 125
              << " ms, print phase change " << advance << " mm\n";
  }
  return halfway;
}
} // namespace

int main() try {
  std::cout << std::fixed << std::setprecision(3);
  const double wrapped = feed(false);
  const double forward = feed(true);
  std::cout << "Midpoint registration error " << forward - wrapped << " mm\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Film registration failed: " << error.what() << '\n';
  return 1;
}
