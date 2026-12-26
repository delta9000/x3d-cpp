// Photograph an unpolarized colour patch through two ideal polarizing
// films. Local +X marks each film's transmission axis. The host applies
// Malus's law to linear light and encodes the result for an sRGB display.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
using x3d::core::SFColor;

namespace {
double expose(double channel, double transmission) {
  const double linear = channel <= 0.04045
                            ? channel / 12.92
                            : std::pow((channel + 0.055) / 1.055, 2.4);
  const double light = linear * transmission;
  return light <= 0.0031308 ? light * 12.92
                            : 1.055 * std::pow(light, 1 / 2.4) - 0.055;
}

struct Exposure {
  int degrees;
  double transmission;
  SFColor display;
};
} // namespace

int main() try {
  constexpr auto rig = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Appearance><UnlitMaterial emissiveColor="0.5 0.8 0.03"/></Appearance>
      <Rectangle2D size="0.1 0.1"/></Shape>
    <Transform rotation="0 0 1 0.523598776">
      <Transform translation="0 0 0.01" scale="2 1 1">
        <Shape DEF="Film"><Rectangle2D size="0.3 0.3"/></Shape>
      </Transform>
      <Transform DEF="Analyzer" translation="0 0 0.02" scale="0.75 1 1">
        <Shape USE="Film"/>
      </Transform>
    </Transform>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(rig, sdk::Encoding::XML));
  auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 3)
    throw std::runtime_error("expected a patch and two films");
  const auto &feed = session->extractor();
  std::ranges::sort(frame.added, {}, [&](auto id) {
    return feed.item(id).worldTransform.transformPoint({}).z;
  });
  const auto &patch = feed.item(frame.added[0]).material;
  if (patch.model != sdk::MaterialModel::Unlit ||
      patch.emissive != SFColor{0.5f, 0.8f, 0.03f})
    throw std::runtime_error("unexpected patch colour");
  const auto [red, green, blue] = patch.emissive;
  std::cout << "Authored sRGB " << red << ' ' << green << ' ' << blue << '\n';
  auto *analyzer = session->scene().defs.at("Analyzer").get();
  constexpr SFColor parallel{0.360780f, 0.585526f, 0.015f};
  constexpr SFColor diagonal{0.256483f, 0.424853f, 0.0075f};
  constexpr Exposure shots[] = {{0, 0.5, parallel},
                                {45, 0.25, diagonal},
                                {90, 0, {}},
                                {180, 0.5, parallel}};
  for (const auto &[degrees, expected, display] : shots) {
    const float angle = degrees * std::numbers::pi_v<float> / 180;
    const x3d::core::SFRotation turn{0, 0, 1, angle};
    if (session->context().writeField(analyzer, "rotation", turn) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("could not rotate analyzer");
    session->tick(degrees / 45.0);
    const auto delta = session->delta();
    if (delta.truncated || delta.replacement)
      throw std::runtime_error("lost the original film placements");
    // transformDirection retains scale. Normalize before taking cos^2.
    const auto a =
        feed.item(frame.added[1]).worldTransform.transformDirection({1, 0, 0});
    const auto b =
        feed.item(frame.added[2]).worldTransform.transformDirection({1, 0, 0});
    const double dot = a.x * b.x + a.y * b.y;
    const double cosine = dot / (std::hypot(a.x, a.y) * std::hypot(b.x, b.y));
    const double t = 0.5 * cosine * cosine;
    const double r = expose(red, t), g = expose(green, t),
                 outB = expose(blue, t);
    std::cout << degrees << " deg, axis dot " << dot << ", transmission " << t
              << ", sRGB " << r << ' ' << g << ' ' << outB << '\n';
    if (!(std::abs(t - expected) < 1e-6 &&
          std::hypot(r - display.r, g - display.g, outB - display.b) < 1e-5))
      throw std::runtime_error("unexpected exposure");
  }
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Polarizer: " << error.what() << '\n';
  return 1;
}
