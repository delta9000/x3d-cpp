// Choose a transit stop marker for a phone. The enhanced marker stays bright
// in shadow and exposes a TouchSensor for the app's departures panel.
#include "x3d/document.hpp"

#include <exception>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
using x3d::core::X3DVersion;

namespace {
constexpr auto basic = R"(<X3D profile="Interchange" version="3.3">
  <Scene>
    <Shape>
      <Appearance><Material diffuseColor="0 0.6 1"/></Appearance>
      <Box size="0.5 0.5 0.1"/>
    </Shape>
  </Scene>
</X3D>)";

constexpr auto enhanced = R"(<X3D profile="Interchange" version="4.0">
  <head><component name="PointingDeviceSensor" level="1"/></head>
  <Scene>
    <Group>
      <TouchSensor DEF="Departures" description="Next departures"/>
      <Shape>
        <Appearance><UnlitMaterial emissiveColor="0 0.6 1"/></Appearance>
        <Box size="0.5 0.5 0.1"/>
      </Shape>
    </Group>
  </Scene>
</X3D>)";

enum class Marker { Tap, Static, None };

// These files are shipped unchanged. Check their actual declarations, even
// if the nodes alone would fit an older edition or smaller profile.
bool accepts(const sdk::X3DDocument &doc, X3DVersion ceiling,
             const sdk::HostCapabilities &phone) {
  const auto edition = doc.scene.sourceVersion;
  return edition && *edition <= ceiling &&
         x3d::runtime::hostComponentShortfalls(
             phone, {doc.profile, edition, doc.head.components})
             .empty();
}
} // namespace

int main() try {
  using Profile = sdk::Profile;
  const auto tap = sdk::parseDocument(enhanced, sdk::Encoding::XML);
  const auto still = sdk::parseDocument(basic, sdk::Encoding::XML);
  const auto high = sdk::validate(tap), low = sdk::validate(still);
  if (!high.valid() || !low.valid())
    throw std::runtime_error("invalid stop marker");
  if (high.versionFit != X3DVersion{4, 0} ||
      low.versionFit != X3DVersion{3, 0} ||
      high.profileFit != Profile::Interactive ||
      low.profileFit != Profile::Interchange)
    throw std::runtime_error("unexpected minimum edition or profile");

  const auto missing = sdk::profileShortfalls(tap.scene, Profile::Interchange);
  if (missing.size() != 1 ||
      missing.front().component != "PointingDeviceSensor" ||
      missing.front().level != 1 ||
      missing.front().nodeTypes != std::vector<std::string>{"TouchSensor"})
    throw std::runtime_error("expected just the tap sensor above Interchange");
  std::cout << "Tap marker needs X3D " << high.versionFit.str() << ", "
            << tap.profileName() << " plus " << missing.front().component
            << " level " << missing.front().level << '\n';

  const sdk::HostCapabilities standard{{}, {Profile::Interchange}};
  const sdk::HostCapabilities touch{{{"PointingDeviceSensor", 1}},
                                    {Profile::Interchange}};
  const sdk::HostCapabilities interactive{{}, {Profile::Interactive}};
  const auto serve = [&](X3DVersion ceiling, const sdk::HostCapabilities &phone,
                         Marker expected) {
    Marker selected = Marker::None;
    if (accepts(tap, ceiling, phone))
      selected = Marker::Tap;
    else if (accepts(still, ceiling, phone))
      selected = Marker::Static;
    std::cout << ceiling.str() << " "
              << x3d::runtime::toString(phone.profiles.at(0)) << " + "
              << phone.components.size() << " extensions -> "
              << (selected == Marker::Tap      ? "tap"
                  : selected == Marker::Static ? "static"
                                               : "none")
              << '\n';
    if (selected != expected)
      throw std::runtime_error("wrong marker for this viewer");
  };
  serve({4, 0}, interactive, Marker::Tap);
  serve({4, 0}, touch, Marker::Tap);
  serve({4, 0}, standard, Marker::Static);
  serve({3, 3}, touch, Marker::Static);
  serve({3, 0}, standard, Marker::None);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Mobile delivery failed: " << error.what() << '\n';
  return 1;
}
