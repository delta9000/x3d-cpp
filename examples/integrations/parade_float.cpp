// A parade float travels folded, then opens for the judges. Check a
// camera preset against both envelopes before making the approval stills.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;

int main() {
  sdk::SessionOptions options;
  options.interaction.navigation = true;
  auto parade = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <Viewpoint DEF="Stand" position="0 0 12" viewAll="true"
      nearDistance=".1" farDistance="4" fieldOfView="1.04719755"/>
  <Switch DEF="Rig" whichChoice="0">
    <Shape><Box size="4 2 1"/></Shape>
    <Transform translation="2 2 0"><Shape><Box size="8 6 1"/></Shape></Transform>
  </Switch>
</Scene></X3D>)"),
                                            options);
  auto &ctx = parade->context();
  const auto &nodes = parade->scene().defs;
  parade->tick(0);
  const auto transit = ctx.cameraWorldPosition();
  // A 60-degree field fits a bounding sphere at one diameter.
  if (!(std::abs(transit.z - std::sqrt(21.)) < .001))
    return 1;
  ctx.postEvent(nodes.at("Rig").get(), "whichChoice", x3d::core::SFInt32{1});
  parade->tick(1);
  auto missesCorner = [&] {
    const auto c = ctx.cameraOf(nullptr);
    const auto top = c.viewMatrix.transformPoint({6, 5, .5f});
    return top.y > -top.z * std::tan(c.fieldOfView / 2);
  };
  // Changing the envelope alone does not reapply the viewAll field.
  if (!missesCorner())
    return 1;
  parade->navigation()->viewAll();
  parade->tick(2);
  const auto eye = ctx.cameraWorldPosition();
  const auto camera = ctx.cameraOf(nullptr);
  const auto far = sdk::readField<float>(*nodes.at("Stand"), "farDistance");
  const auto clearance = camera.farPlane - (eye.z + .5f);
  std::cout << "Folded distance " << transit.z << " m, deployed " << eye.z
            << " m, back clip margin " << clearance << " m\n";
  return !(std::hypot(eye.x - 2, eye.y - 2, eye.z - std::sqrt(101.)) < .001 &&
           !missesCorner() && clearance > 0 && clearance < .11 && far &&
           *far == camera.farPlane);
}
