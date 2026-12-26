// Proof an eight-dot embossing die. Its face must reverse the order of
// cells AND the two columns in each cell. Dimensions below are in mm.
#include "x3d/nodes/Group.hpp"
#include "x3d/nodes/Transform.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto jig = R"(<X3D profile="Full" version="4.0"><Scene>
    <Transform scale="0.001 0.001 0.001">
      <Group DEF="Strip">
        <Shape DEF="Pin"><Sphere radius="0.75"/></Shape>
      </Group>
      <Transform translation="14.5 -12 0" scale="-1 1 1">
        <Group USE="Strip"/>
      </Transform>
    </Transform>
  </Scene></X3D>)";
  auto doc = sdk::parseDocument(jig, sdk::Encoding::XML);
  const auto pin = doc.scene.defs.at("Pin");
  constexpr std::u32string_view cells = U"\u280b\u2800\u2895";
  x3d::core::MFNode pins;
  for (std::size_t cell = 0; cell < cells.size(); ++cell) {
    const auto pattern = cells[cell] - U'\u2800';
    if (pattern > 255)
      throw std::runtime_error("expected Unicode braille patterns");
    for (int bit = 0; bit < 8; ++bit) {
      if (!(pattern & (1u << bit)))
        continue;
      // Dots 7 and 8 extend the traditional six-dot cell along its base.
      const int col = bit < 6 ? bit / 3 : bit - 6;
      const int row = bit < 6 ? bit % 3 : 3;
      auto holder = std::make_shared<x3d::nodes::Transform>();
      holder->setTranslation({6.f * cell + 2.5f * col, -2.5f * row, -0.25f});
      holder->setChildren({pin});
      pins.push_back(holder);
    }
  }
  dynamic_cast<x3d::nodes::Group &>(*doc.scene.defs.at("Strip"))
      .setChildren(std::move(pins));
  auto session = sdk::RuntimeSession::create(std::move(doc));
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 14)
    throw std::runtime_error("expected seven pins on each face");

  // All picks name one node. Its worldTransform follows just the first
  // path, so measure the actual hit point on each placement instead.
  auto &ctx = session->context();
  const auto first = ctx.worldTransform(pin.get()).transformPoint({});
  int raised = 0, firstPath = 0;
  const auto scan = [&](float top) {
    std::u32string proof(3, U'\u2800');
    constexpr int dots[4][2] = {{1, 4}, {2, 5}, {3, 6}, {7, 8}};
    for (int cell = 0; cell < 3; ++cell)
      for (int row = 0; row < 4; ++row)
        for (int col = 0; col < 2; ++col) {
          const float x = (6 * cell + 2.5f * col) / 1000;
          const float y = (top - 2.5f * row) / 1000;
          const auto hit = ctx.pick({{x, y, 0.002f}, {0, 0, -1}});
          if (hit.budgetExceeded)
            throw std::runtime_error("incomplete surface scan");
          if (!hit.hit)
            continue;
          if (hit.node != pin.get() ||
              !(std::abs(1000 * hit.point.z - 0.5f) < 0.001f))
            throw std::runtime_error("incorrect pin or relief height");
          proof[cell] |= 1u << (dots[row][col] - 1);
          ++raised;
          if (std::hypot(hit.point.x - first.x, hit.point.y - first.y) < 1e-6f)
            ++firstPath;
        }
    return proof;
  };
  if (scan(0) != cells || scan(-12) != U"\u286a\u2800\u2819" || raised != 14 ||
      firstPath != 1)
    throw std::runtime_error("embossing proof disagrees with die");
  std::cout << "Reading and mirrored die each have " << raised / 2
            << " dots at 0.5 mm relief. First path matches " << firstPath
            << " of " << raised << " positions.\n";
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Braille proof failed: " << e.what() << '\n';
  return 1;
}
