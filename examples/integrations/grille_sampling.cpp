// Preflight an elevation photo of a perforated sunshade. Budget two
// samples per hole pitch after an automatic camera fit.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto model =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
  <OrthoViewpoint viewAll="true" fieldOfView="-1 -1 1 1" description="Facade">
    <NavigationInfo containerField="navigationInfo" type='"EXAMINE"' transitionType='"TELEPORT"'/>
  </OrthoViewpoint>
  <Transform translation="6 7 0"><Shape>
    <Rectangle2D DEF="Grille" size="4 3">
      <MetadataDouble containerField="metadata" name="pitch_m" reference="urn:shade:pattern" value=".008"/>
    </Rectangle2D>
  </Shape></Transform>
</Scene></X3D>)",
                                                     sdk::Encoding::XML),
                                  options);
  model->tick(0);
  const auto &panel = *model->scene().defs.at("Grille");
  const auto tag = sdk::readField<x3d::core::SFNode>(panel, "metadata").value();
  const auto pitch =
      sdk::readField<x3d::core::MFDouble>(*tag, "value").value().at(0);
  const auto camera = model->extractor().camera();
  const auto fov = camera.orthoBounds();
  // Fitting encloses the 5 m diagonal, with the grille at image centre.
  const double span = fov[2] - fov[0];
  const auto centre = sdk::cameraRay(camera, {0, 0, 1000, 1000}, 500, 500);
  if (!(camera.ortho && std::abs(span - 5) < .001 &&
        std::hypot(centre.origin.x - 6, centre.origin.y - 7) < .001))
    return 1;
  const auto samples = [&](int pixels) { return pixels * pitch / span; };
  std::cout << "Minimum square side " << std::ceil(2 * span / pitch)
            << " px, 1000 px gives " << samples(1000)
            << " samples per hole pitch\n";
  return !(std::abs(samples(1000) - 1.6) < .001 && samples(1249) < 2 &&
           samples(1250) >= 2);
}
