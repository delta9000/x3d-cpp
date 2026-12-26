// Audit a rock core rack. A 20 mm deep scan across the fronts of the
// trays checks which labels are flush and which samples need resealing.
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>

namespace sdk = x3d::sdk;

int main() try {
  // Trays are one metre long. A and B start at z = 0, C sticks out
  // 50 mm and D sits 50 mm behind the front of the rack.
  constexpr auto rack = R"(<X3D profile="Full" version="4.0"><Scene>
    <Group DEF="Trays">
      <Transform translation="-.225 0 .5">
        <Shape><Box DEF="A" size=".12 .08 1">
          <MetadataBoolean containerField="metadata" name="sealed_logged" value="true true"/>
        </Box></Shape>
      </Transform>
      <Transform translation="-.075 0 .5">
        <Shape><Box DEF="B" size=".12 .08 1">
          <MetadataBoolean containerField="metadata" name="sealed_logged" value="false true"/>
        </Box></Shape>
      </Transform>
      <Transform translation=".075 0 .45">
        <Shape><Box DEF="C" size=".12 .08 1">
          <MetadataBoolean containerField="metadata" name="sealed_logged" value="true false"/>
        </Box></Shape>
      </Transform>
      <Transform translation=".225 0 .55">
        <Shape><Box DEF="D" size=".12 .08 1">
          <MetadataBoolean containerField="metadata" name="sealed_logged" value="true true"/>
        </Box></Shape>
      </Transform>
    </Group>
    <VolumePickSensor DEF="Fronts" intersectionType="GEOMETRY" sortOrder="ALL">
      <Box DEF="Strip" containerField="pickingGeometry" size=".6 .1 .02"/>
      <Group USE="Trays" containerField="pickTarget"/>
    </VolumePickSensor>
    <VolumePickSensor DEF="Occupied" intersectionType="BOUNDS" sortOrder="ALL">
      <Box USE="Strip" containerField="pickingGeometry"/>
      <Group USE="Trays" containerField="pickTarget"/>
    </VolumePickSensor>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(rack, sdk::Encoding::XML));
  session->tick(0);
  using Labels = std::set<std::string>;
  const auto scan = [&](const char *name) {
    const auto sensor = session->scene().defs.at(name);
    const auto hits =
        sdk::readField<x3d::core::MFNode>(*sensor, "pickedGeometry").value();
    Labels labels;
    for (const auto &hit : hits)
      labels.insert(sdk::formatNodePath(session->pathOf(hit.get()).value()));
    if (labels.size() != hits.size())
      throw std::runtime_error("duplicate tray label");
    return labels;
  };
  const auto flush = scan("Fronts");
  const auto occupied = scan("Occupied");
  Labels reseal, log, protruding;
  for (const auto &label : occupied) {
    const auto box = session->scene().defs.at(label);
    const auto meta =
        sdk::readField<x3d::core::SFNode>(*box, "metadata").value();
    if (!meta ||
        sdk::readField<std::string>(*meta, "name").value() != "sealed_logged")
      throw std::runtime_error("missing sample record");
    const auto flags =
        sdk::readField<x3d::core::MFBool>(*meta, "value").value();
    if (flags.size() != 2)
      throw std::runtime_error("incomplete sample record");
    if (!flags[0])
      reseal.insert(label);
    if (!flags[1])
      log.insert(label);
    if (!flush.contains(label))
      protruding.insert(label);
    std::cout << "Tray " << label
              << (flush.contains(label) ? " flush" : " protruding")
              << (flags[0] ? " sealed" : " needs seal")
              << (flags[1] ? " logged" : " needs log entry") << '\n';
  }
  std::cout << flush.size() << " flush fronts, " << occupied.size()
            << " trays in the 20 mm strip\n";
  if (flush != Labels{"A", "B"} || occupied != Labels{"A", "B", "C"} ||
      reseal != Labels{"B"} || log != Labels{"C"} || protruding != Labels{"C"})
    throw std::runtime_error("incorrect archive work list");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Core archive failed: " << error.what() << '\n';
  return 1;
}
