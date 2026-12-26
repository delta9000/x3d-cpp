// Sample the gap between a rail platform and a carriage with a downward
// line scanner. A continuous track bed returns a hit even inside the gap.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto station = R"(<X3D profile="Interchange" version="4.0"><Scene>
  <Transform translation="0 -0.1 0">
    <Shape><Box size="10 0.2 6"/></Shape>
  </Transform>
  <Transform translation="0 0.9 1">
    <Shape><Box size="10 0.2 2"/></Shape>
  </Transform>
  <Transform DEF="Car" translation="0 0.94 -1.08">
    <Shape><Box size="8 0.2 2"/></Shape>
  </Transform>
</Scene></X3D>)";
}

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(station, sdk::Encoding::XML));
  const auto ray = [](float z) { return sdk::Ray{{0, 2, z}, {0, -1, 0}}; };
  // A geometric hit can predate its renderer handle.
  const auto early = session->pickAll(ray(0.2f), 1);
  if (early.total != 2 || early.hits.size() != 1)
    throw std::runtime_error("expected platform and track bed");
  std::cout << "Render handle before extraction available "
            << (early.hits.front().itemId != sdk::kInvalidRenderItemId) << '\n';
  session->fullSnapshot();

  const auto scan = [&](float z) {
    const auto result = session->pickAll(ray(z), 1);
    if (result.budgetExceeded || result.hits.size() != 1 ||
        result.hits.front().itemId == sdk::kInvalidRenderItemId)
      throw std::runtime_error("missing scanner return");
    const auto y = result.hits.front().point.y;
    if (!std::isfinite(y) || result.total != (y > 0.5f ? 2u : 1u))
      throw std::runtime_error("unexpected reflector count");
    return y;
  };

  const auto measure = [&](double nominalGap, double nominalStep) {
    const auto edge = [&](float deck) {
      float voidPoint = -0.01f;
      if (scan(voidPoint) > 0.5f || scan(deck) < 0.5f)
        throw std::runtime_error("no bracket for deck edge");
      for (int i = 0; i < 16; ++i) {
        const auto z = (deck + voidPoint) / 2;
        (scan(z) > 0.5f ? deck : voidPoint) = z;
      }
      return deck;
    };
    const auto gap = 1000 * (edge(0.2f) - edge(-0.2f));
    const auto step = 1000 * (scan(-0.2f) - scan(0.2f));
    std::cout << "Boarding gap " << gap << " mm, vertical step " << step
              << " mm\n";
    if (!(std::abs(gap - nominalGap) < 0.1 &&
          std::abs(step - nominalStep) < 0.1))
      throw std::runtime_error("scanner disagrees with carriage pose");
  };

  measure(80, 40);
  // Simulate an inward shift and a suspension drop under load.
  auto car = session->scene().defs.at("Car");
  if (session->context().postEvent(car.get(), "set_translation",
                                   x3d::core::SFVec3f{0, 0.895f, -1.055f}) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("carriage pose rejected");
  session->tick(1);
  session->delta();
  measure(55, -5);
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Platform scan failed: " << e.what() << '\n';
  return 1;
}
