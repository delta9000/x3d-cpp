// Reconcile a flooring sample's shipping mass against a showroom GLB that hides
// the cork.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  auto panel = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform translation="0 .005 0">
      <Shape visible="true">
        <MetadataDouble name="density" reference="urn:stock:kg-per-m3" value="700" containerField="metadata"/>
        <Box size=".6 .01 .3"/>
      </Shape>
    </Transform>
    <Transform translation="0 -.0025 0">
      <Shape DEF="Cork" visible="false">
        <MetadataDouble name="density" reference="urn:stock:kg-per-m3" value="200" containerField="metadata"/>
        <Box size=".6 .005 .3"/>
      </Shape>
    </Transform>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto &feed = panel->extractor();
  auto exportMass = [&](std::size_t layers) {
    const auto frame = panel->fullSnapshot();
    sdk::GltfWriteReport report;
    const auto glb = sdk::writeGlb(feed, frame.added, {}, &report);
    if (glb.empty() || report.nodes != layers || frame.added.size() != layers)
      return -1.;
    double kg = 0;
    for (auto id : frame.added) {
      auto record = sdk::readField<x3d::core::SFNode>(
                        *feed.item(id).path.back(), "metadata")
                        .value();
      if (sdk::readField<x3d::core::SFString>(*record, "reference").value() !=
          "urn:stock:kg-per-m3")
        return -1.;
      const auto density =
          sdk::readField<x3d::core::MFDouble>(*record, "value").value().at(0);
      const auto size = feed.localBounds(id).size();
      kg += density * size.x * size.y * size.z;
    }
    return kg;
  };
  const double preview = exportMass(1);
  if (panel->context().writeField(panel->scene().defs.at("Cork").get(),
                                  "visible", true) != sdk::FieldWriteResult::Ok)
    return 1;
  panel->tick(1);
  const double shipped = exportMass(2);
  std::cout << "Showroom layers weigh " << preview << " kg, packed sample "
            << shipped << " kg, omitted cork " << 1000 * (shipped - preview)
            << " g\n";
  return !(std::abs(preview - 1.26) < 1e-5 && std::abs(shipped - 1.44) < 1e-5);
}
