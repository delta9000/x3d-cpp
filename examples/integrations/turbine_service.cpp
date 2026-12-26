// Size a lifting fixture for a pair of opposing turbine blades. Isolate
// the rotor from the casing while keeping both in the same assembly.
#include "x3d/session.hpp"

#include <cmath>
#include <cstddef>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto turbine = R"(<X3D profile="Full" version="4.0"><Scene>
  <CADAssembly name="Power turbine">
    <CADLayer DEF="Housing" name="Fixed parts">
      <CADPart name="Casing">
        <CADFace name="Outer envelope">
          <Shape containerField="shape"><Cylinder radius=".21" height=".12"/></Shape>
        </CADFace>
      </CADPart>
    </CADLayer>
    <CADLayer DEF="Rotor" name="Rotating parts">
      <CADPart name="Port blade" translation="-.125 0 0">
        <CADFace name="Blade envelope">
          <Shape DEF="Blade" containerField="shape"><Box size=".12 .03 .04"/></Shape>
        </CADFace>
      </CADPart>
      <CADPart name="Starboard blade" translation=".125 0 0">
        <CADFace name="Blade envelope"><Shape USE="Blade" containerField="shape"/></CADFace>
      </CADPart>
    </CADLayer>
  </CADAssembly>
</Scene></X3D>)";
} // namespace

int main() try {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(turbine, sdk::Encoding::XML));
  const auto &feed = session->extractor();
  const auto measure = [&](const char *stage, std::size_t parts, double mm) {
    const auto bounds = feed.sceneWorldBounds();
    if (feed.itemCount() != parts || bounds.empty != (parts == 0))
      throw std::runtime_error("wrong number of visible turbine parts");
    if (bounds.empty) {
      std::cout << stage << " has no measurable span\n";
      return;
    }
    const double span = 1000 * (bounds.max.x - bounds.min.x);
    std::cout << stage << " spans " << span << " mm across " << parts
              << (parts == 1 ? " part\n" : " parts\n");
    if (!(std::abs(span - mm) < .01))
      throw std::runtime_error("span disagrees with assembly drawing");
  };
  double time = 0;
  const auto show = [&](const char *layer, bool visible) {
    auto node = session->scene().defs.at(layer);
    if (session->context().postEvent(node.get(), "set_visible", visible) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("layer toggle rejected");
    session->tick(++time);
    const auto changes = session->delta();
    // Hiding one layer can invalidate even the handles of surviving parts.
    std::cout << layer << " toggle removed " << changes.removed.size()
              << " placements and added " << changes.added.size() << '\n';
    if (changes.truncated)
      throw std::runtime_error("partial parts list");
  };
  if (session->fullSnapshot().truncated)
    throw std::runtime_error("partial initial parts list");
  measure("Assembled", 3, 420);
  show("Housing", false);
  // Centres are 250 mm apart. Each tip projects another 60 mm.
  measure("Rotor only", 2, 250 + 2 * 60);
  show("Rotor", false);
  measure("Empty fixture", 0, 0);
  show("Housing", true);
  measure("Casing only", 1, 420);
  show("Rotor", true);
  measure("Reassembled", 3, 420);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Turbine inspection failed: " << error.what() << '\n';
  return 1;
}
