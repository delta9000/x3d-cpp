// Check the foil die for WAVE, volume II, on a round-backed binding.
// The title runs across the spine. Measure the foil along the curve in mm.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>

namespace sdk = x3d::sdk;

namespace {
// Synthetic display face with a tight AV pair and a swash on the E.
// The only inputs to this shaper are the two ASCII lines below.
sdk::ShapedTextLine shape(const sdk::TextShapingRequest &request) {
  sdk::ShapedTextLine line;
  char previous = 0;
  for (char letter : request.text) {
    if (previous == 'A' && letter == 'V')
      line.advanceEm -= 0.125f;
    sdk::GlyphMetrics box;
    box.hasGlyphBox = true;
    box.advanceEm = letter == 'I' ? 0.25f : 0.625f;
    box.sizeX = box.advanceEm + (letter == 'E' ? 0.125f : 0.f);
    line.glyphs.push_back(
        {line.advanceEm, 0, sdk::GlyphResult::makeReady(box)});
    line.advanceEm += box.advanceEm;
    previous = letter;
  }
  return line;
}
} // namespace

int main() try {
  constexpr auto die = R"(<X3D profile="Full" version="4.0"><Scene>
    <Shape><Text DEF="Foil" string='"WAVE" "II"'>
      <FontStyle size="0.008" spacing="1.25" justify='"MIDDLE" "FIRST"'/>
    </Text></Shape>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  options.meshOptions.fontShaper = shape;
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(die, sdk::Encoding::XML), std::move(options));
  session->tick(0);
  const auto snapshot = session->fullSnapshot();
  const auto &mesh = session->extractor().item(snapshot.added.at(0)).mesh;
  if (!mesh || !mesh->isGlyphMesh || mesh->positions.size() != 24)
    throw std::runtime_error("expected six foil impressions");

  const auto &vertices = mesh->positions;
  const double leading = 1000.0 * (vertices[0].y - vertices[16].y);
  const auto [left, right] =
      std::minmax_element(vertices.begin(), vertices.begin() + 16,
                          [](auto a, auto b) { return a.x < b.x; });
  const double lo = 1000.0 * left->x, hi = 1000.0 * right->x;
  const auto bounds = sdk::readField<x3d::core::SFVec2f>(
                          *session->scene().defs.at("Foil"), "textBounds")
                          .value();
  // Four 5 mm advances less 1 mm for AV. The swash adds 1 mm on the right.
  if (!(std::abs(lo + 9.5) < 1e-4 && std::abs(hi - 10.5) < 1e-4 &&
        std::abs(leading - 10) < 1e-4 && std::abs(bounds.x * 1000 - 20) < 1e-4))
    throw std::runtime_error("incorrect foil placement or pitch");

  // MIDDLE centers the advance. Center the actual ink before bending the die.
  constexpr double radius = 20, halfArc = 11;
  const double shift = -(lo + hi) / 2;
  const double margin = halfArc - std::max(hi + shift, -lo - shift);
  const auto project = [&](double s) {
    return radius * std::sin((s + shift) / radius);
  };
  const double chord = project(hi) - project(lo);
  std::cout << "WAVE, volume II: " << leading << " mm pitch, " << hi - lo
            << " mm foil arc, " << chord << " mm front view. Shift " << shift
            << " mm for " << margin << " mm at each joint.\n";
  if (!(halfArc - hi < 1 && std::abs(margin - 1) < 1e-4 &&
        std::abs(chord - 19.17702) < 1e-4))
    throw std::runtime_error("foil infringes the joint allowance");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Spine proof failed: " << error.what() << '\n';
  return 1;
}
