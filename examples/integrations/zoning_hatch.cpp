// Proof a district's land-use legend before printing. Sum parcel areas in
// square metres by visible symbol, including the overlay-only green belt.
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto district = R"X3D(<X3D profile="Full" version="4.0"><Scene>
  <Transform translation="10 5 0"><Shape>
    <Appearance><Material diffuseColor="0.8 0.5 0.3"/></Appearance>
    <Rectangle2D DEF="Lot" size="20 10"/>
  </Shape></Transform>
  <Transform translation="40 5 0" scale="2 1 1"><Shape>
    <Appearance><FillProperties/></Appearance>
    <Rectangle2D USE="Lot"/>
  </Shape></Transform>
  <Transform translation="90 5 0" scale="3 1 1"><Shape>
    <Appearance><FillProperties DEF="GreenBelt" hatchStyle="3"
                   hatchColor="0 1 0" filled="false"/></Appearance>
    <Rectangle2D USE="Lot"/>
  </Shape></Transform>
</Scene></X3D>)X3D";

struct Areas {
  double housing = 0;
  double pending = 0;
  double protectedLand = 0;
  double blank = 0;
  bool operator==(const Areas &) const = default;
};

Areas proof(const sdk::SceneExtractor &feed, const sdk::RenderDelta &frame) {
  Areas totals;
  for (const auto id : frame.added) {
    const auto &item = feed.item(id);
    // The three parcels are axis-aligned rectangles on the XY plan.
    const auto bounds = feed.localBounds(id);
    if (bounds.empty)
      throw std::runtime_error("missing lot dimensions");
    const auto lo = item.worldTransform.transformPoint(bounds.min);
    const auto hi = item.worldTransform.transformPoint(bounds.max);
    const double area = std::abs((hi.x - lo.x) * (hi.y - lo.y));
    const auto &symbol = item.material.fill;
    const auto color = symbol.hatchColor;
    if (!symbol.hatched) {
      if (symbol.filled)
        totals.housing += area;
      else
        totals.blank += area;
    } else if (symbol.filled && symbol.hatchStyle == 1 && color.r == 1 &&
               color.g == 1 && color.b == 1) {
      totals.pending += area;
    } else if (!symbol.filled && symbol.hatchStyle == 3 && color.r == 0 &&
               color.g == 1 && color.b == 0) {
      totals.protectedLand += area;
    } else {
      throw std::runtime_error("parcel symbol absent from print legend");
    }
  }
  std::cout << "Land use (m^2)  housing " << totals.housing << ", pending "
            << totals.pending << ", green belt " << totals.protectedLand
            << ", blank " << totals.blank << '\n';
  return totals;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(district, sdk::Encoding::XML));
  const auto frame = session->fullSnapshot();
  const auto &feed = session->extractor();
  // From west to east the strips are 20, 40 and 60 m wide, all 10 m deep.
  if (frame.truncated || frame.added.size() != 3 ||
      proof(feed, frame) != Areas{200, 400, 600, 0})
    throw std::runtime_error("wrong district legend or parcel areas");

  // Suppressing hatches on an unfilled parcel leaves a hole on the print.
  auto *belt = session->scene().defs.at("GreenBelt").get();
  if (session->context().writeField(belt, "hatched", false) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("could not hide green belt overlay");
  session->tick(1);
  const auto edits = session->delta();
  if (edits.truncated || !edits.added.empty() || !edits.removed.empty() ||
      !edits.updatedGeometry.empty() || edits.updatedMaterial.size() != 1 ||
      proof(feed, frame) != Areas{200, 400, 0, 600})
    throw std::runtime_error("missing unmarked green belt");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Zoning proof failed: " << error.what() << '\n';
  return 1;
}
