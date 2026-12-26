// Repeat a model tide and measure dry clearance at a tidal causeway.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>
namespace sdk = x3d::sdk;
int main() {
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
<SplineScalarInterpolator DEF="Tide" closed="true" key="0 .25 .5 .75 1" keyValue="2 4 2 0 2">
  <MetadataDouble containerField="metadata" name="period" reference="urn:tide:hours" value="12"/>
</SplineScalarInterpolator>
<Transform DEF="Deck" translation="0 2.5 0"/>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto &defs = session->scene().defs;
  const auto tide = defs.at("Tide");
  const auto tag = sdk::readField<x3d::core::SFNode>(*tide, "metadata").value();
  const double period =
      sdk::readField<x3d::core::MFDouble>(*tag, "value").value().at(0);
  const double deck =
      sdk::readField<x3d::core::SFVec3f>(*defs.at("Deck"), "translation")
          .value()
          .y;
  int tick = 0;
  auto clearance = [&](double hours) {
    if (session->context().postEvent(tide.get(), "set_fraction",
                                     float(hours / period)) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("tide query rejected");
    session->tick(++tick);
    return deck - sdk::readField<float>(*tide, "value_changed").value();
  };
  // The end tangent is 2 m per segment, adding 0.25 m at the first midpoint.
  double before = clearance(10.5);
  double raw = clearance(13.5);
  double after = clearance(std::fmod(13.5, period));
  std::cout << "Clearance before midnight " << before << " m, after midnight "
            << after << " m, unwrapped query " << raw << " m\n";
  return !(before == 1.75 && raw == .5 && after == -.75 &&
           clearance(12) == clearance(0));
}
