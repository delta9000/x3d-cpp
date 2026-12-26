// Order prefabricated timber floor panels for two storeys. A design has two
// part numbers but the purchase order counts every physical placement.
#include "x3d/sdk.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

namespace {
// Compare two ways to revise a panel specification. Report any stale name,
// but let a future builder that cleans it up pass the same test.
void revisePanel() {
  sdk::SceneBuilder draft;
  auto panel = draft.add("Shape");
  auto old = panel.add("Box", "geometry").def("Panel");
  panel.add("Sphere", "geometry");
  const auto stale = draft.document().scene.resolve("Panel") == old.shared();
  const auto xml = sdk::XmlWriter{}.writeDocument(draft.document());
  if (xml.find("Sphere") == std::string::npos ||
      xml.find("Panel") != std::string::npos)
    throw std::runtime_error("unexpected geometry after replacement");
  std::cout << "Direct replacement retained the old DEF: "
            << (stale ? "yes" : "no") << '\n';
  try {
    panel.add("Box", "geometry").def("Panel");
    std::cout << "Panel name available after replacement\n";
  } catch (const std::invalid_argument &error) {
    if (!stale)
      throw;
    std::cout << "Reuse rejected: " << error.what() << '\n';
  }

  // In a fresh draft, remove the old geometry before reusing the name.
  sdk::SceneBuilder revision;
  auto part = revision.add("Shape");
  part.add("Box", "geometry").def("Panel");
  revision.remove(part, "geometry", 0);
  auto replacement = revision.create("Box").set("size", "6 0.16 1.2");
  revision.insert(part, "geometry", 0, replacement);
  replacement.def("Panel");
  if (revision.document().scene.resolve("Panel") != replacement.shared())
    throw std::runtime_error("panel identifier was not rebound");
}
} // namespace

int main() try {
  revisePanel();
  sdk::SceneBuilder plan;
  plan.document().version = "4.0";
  auto edge = plan.create("Shape").def("Edge");
  auto standard = plan.create("Shape").def("Standard");
  edge.add("Box", "geometry").set("size", "6 0.16 1.2");
  standard.add("Box", "geometry").set("size", "6 0.16 2.4");

  // Use insert for a change request. add would replace existing geometry.
  try {
    plan.insert(edge, "geometry", 0, plan.create("Box"));
    throw std::runtime_error("duplicate panel specification was accepted");
  } catch (const std::invalid_argument &) {
    // The occupied slot is protected.
  }

  auto floor = plan.create("Group").def("Floor");
  for (float z : {0.6f, 2.4f, 4.8f, 7.2f, 9.0f}) {
    floor.add("Transform", "children")
        .set("translation", x3d::core::SFVec3f{3, 0, z})
        .add(z < 1 || z > 8 ? edge : standard);
  }
  for (float y : {0.f, 3.f})
    plan.add("Transform")
        .set("translation", x3d::core::SFVec3f{0, y, 0})
        .add(floor);

  // Count parts in the delivered document, so lost USE links fail the order
  // check.
  const auto json = sdk::JsonWriter{}.writeDocument(plan.document());
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(json, sdk::Encoding::JSON));
  const auto frame = session->fullSnapshot();
  const auto &parts = session->scene().defs;
  const auto &feed = session->extractor();
  int edges = 0, standards = 0;
  double area = 0, volume = 0;
  for (auto id : frame.added) {
    const auto &item = feed.item(id);
    if (item.path.empty())
      throw std::runtime_error("unnamed placement");
    if (item.path.back() == parts.at("Edge").get())
      ++edges;
    else if (item.path.back() == parts.at("Standard").get())
      ++standards;
    else
      throw std::runtime_error("unrecognised panel specification");
    const auto size = feed.localBounds(id).size();
    const double footprint = static_cast<double>(size.x) * size.z;
    area += footprint;
    volume += footprint * size.y;
  }
  // Compare with the building footprint, independently of the bill of parts.
  if (edges != 4 || standards != 6 || !(std::abs(area - 2 * 6 * 9.6) < 0.001) ||
      !(std::abs(volume - 18.432) < 0.001))
    throw std::runtime_error("order does not match the two 6 by 9.6 m floors");
  std::cout << edges << " edge panels, " << standards << " standard panels, "
            << area << " m^2 of flooring, " << volume << " m^3 of timber\n";
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Panel order failed: " << error.what() << '\n';
  return 1;
}
