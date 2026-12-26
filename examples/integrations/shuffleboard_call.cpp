// A deck shuffleboard judge requires the whole disc beyond a painted line.
// The line is specified on an overhead replay in lower-left pixel coordinates.
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  auto game =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <NavigationInfo visibilityLimit="2"/>
 <OrthoViewpoint description="Overhead" position="0 5 0" orientation="1 0 0 -1.570796327"
                 fieldOfView="-1 -4 1 4">
   <NavigationInfo containerField="navigationInfo" type='"NONE"' visibilityLimit="6"/>
   <MetadataInteger containerField="metadata" name="stripe_px" value="700" reference="urn:deck:200x800"/>
 </OrthoViewpoint>
 <Transform translation="-.3 0 -3.2"><Shape DEF="Gold"><Cylinder radius=".1" height=".02"/></Shape></Transform>
 <Transform translation=".3 0 -3.05"><Shape DEF="Blue"><Cylinder radius=".1" height=".02"/></Shape></Transform>
</Scene></X3D>)",
                                                     sdk::Encoding::XML));
  auto &ctx = game->context();
  ctx.setSurface({200, 800});
  game->tick(0);
  game->tick(.1);
  const auto camera = ctx.cameraOf(nullptr);
  const auto label =
      sdk::readField<SFNode>(*ctx.boundViewpoint(), "metadata").value();
  const auto row = sdk::readField<MFInt32>(*label, "value").value().at(0);
  const auto stripe = sdk::cameraRay(camera, {0, 0, 200, 800, .25f}, 100, row);
  if (ctx.viewpoints().at(0).description != "Overhead" ||
      camera.farPlane != 6 || !(stripe.direction.y < -.999f))
    return 1;
  int points = 0;
  const auto frame = game->fullSnapshot();
  if (frame.added.size() != 2)
    return 3;
  for (auto id : frame.added) {
    const auto &feed = game->extractor();
    const auto &disc = feed.item(id);
    const auto box = feed.localBounds(id).transformed(disc.worldTransform);
    const float gap = 1000 * (stripe.origin.z - box.max.z);
    if (gap > 0)
      ++points;
    const auto name = disc.path.back()->getDEF();
    std::cout << name << " trailing edge at " << gap << " mm past line\n";
    if (!(std::abs(gap - (name == "Gold" ? 100 : -50)) < .01))
      return 2;
  }
  return points != 1;
}
