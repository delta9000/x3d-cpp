// Grade a 400 x 600 mm skirt panel at the waist, holding the hem fixed.
// The swatch on the right uses the very same Shape as the editable panel.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

namespace {
constexpr auto pattern = R"(<X3D profile="Full" version="4.0"><Scene>
  <HAnimSegment name="pelvis">
    <Coordinate DEF="Cut" containerField="coord"
                point="-0.2 0 0  0.2 0 0  0.2 0.6 0  -0.2 0.6 0"/>
    <HAnimDisplacer DEF="Ease" coordIndex="2 3"
                    displacements="0.02 0 0  -0.02 0 0" weight="0"/>
    <Shape DEF="Panel">
      <IndexedFaceSet coordIndex="0 1 2 3 -1">
        <Coordinate USE="Cut"/>
      </IndexedFaceSet>
    </Shape>
  </HAnimSegment>
  <Transform translation="0.6 0 0"><Shape USE="Panel"/></Transform>
</Scene></X3D>)";

// Integrate the deformed triangles. The authored points stay unchanged.
double area(const sdk::RenderItem &item) {
  if (!item.mesh || item.mesh->indices.size() != 6)
    throw std::runtime_error("expected a two-triangle pattern");
  const auto point = [&](std::size_t i) {
    return item.mesh->positions.at(item.mesh->indices.at(i));
  };
  double sum = 0;
  for (std::size_t i : {0, 3}) {
    const auto a = point(i), b = point(i + 1), c = point(i + 2);
    sum +=
        0.5 * std::abs((b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y));
  }
  return sum;
}
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(pattern, sdk::Encoding::XML));
  const auto baseline = session->fullSnapshot();
  if (baseline.added.size() != 2)
    throw std::runtime_error("expected two panel placements");
  auto &feed = session->extractor();
  auto graded = baseline.added.front(), reference = baseline.added.back();
  if (feed.item(graded).worldTransform.transformPoint({}).x > 0)
    std::swap(graded, reference);
  const auto &defs = session->scene().defs;
  double time = 0;
  for (float weight : {0.5f, 1.f, 0.f}) {
    if (session->context().postEvent(defs.at("Ease").get(), "set_weight",
                                     weight) != sdk::FieldWriteResult::Ok)
      throw std::runtime_error("grade rejected");
    session->tick(++time);
    const auto changes = session->delta();
    const double actual = area(feed.item(graded));
    const auto authored =
        sdk::readField<x3d::core::MFVec3f>(*defs.at("Cut"), "point").value();
    std::cout << "Waist increase " << 40 * weight << " mm, cloth " << actual
              << " m^2, extra " << std::round((actual - 0.24) * 10000)
              << " cm^2\n";
    // Trapezoid area = height times average of the hem and waist widths.
    if (changes.updatedGeometry != std::vector{graded} ||
        authored.at(2).x != 0.2f ||
        !(std::abs(area(feed.item(reference)) - 0.24) < 1e-6 &&
          std::abs(actual - 0.6 * (0.4 + 0.02 * weight)) < 1e-6))
      throw std::runtime_error(
          "grade changed the master or yielded wrong cut area");
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Pattern grading failed: " << e.what() << '\n';
  return 1;
}
