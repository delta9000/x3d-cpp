// An eccentric ball raises a flat follower in a toy cuckoo automaton.
// Compare the turning collision part with the hidden assembly's guide box.
#include "BodyShape.hpp"
#include "x3d/nodes/MetadataFloat.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
namespace rt = x3d::runtime;
namespace xn = x3d::nodes;
int main() {
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
  <CollidableOffset DEF="Cam" translation="0 .1 0" rotation="0 0 1 -1.57079633"
      bboxCenter=".015 0 0" bboxSize=".04 .04 .04" bboxDisplay="true" visible="false">
    <MetadataFloat containerField="metadata" name="releaseHeight" reference="urn:toy:metres" value=".13"/>
    <CollidableShape containerField="collidable" translation=".015 0 0">
      <Shape containerField="shape"><Sphere radius=".02"/></Shape>
    </CollidableShape>
  </CollidableOffset></Scene></X3D>)",
                         sdk::Encoding::XML));
  const auto cam = s->scene().defs.at("Cam");
  const auto &node = dynamic_cast<const xn::CollidableOffset &>(*cam);
  const auto release =
      dynamic_cast<const xn::MetadataFloat &>(*node.getMetadata())
          .getValue()
          .at(0);
  if (!s->fullSnapshot().added.empty())
    return 1;
  auto height = [&]() {
    rt::BodyShape wheel;
    if (!rt::buildBodyShape(x3d::core::MFNode{cam},
                            s->context().geoProjection(), {}, wheel))
      return -1.f;
    const auto &ball = wheel.shape.parts.at(0);
    const float top = ball.translation.y + ball.shape.sphereRadius;
    const auto guide = s->extractor().boundingBoxDisplays().at(0);
    const auto box = sdk::Aabb::fromCenterSize(guide.center, guide.size)
                         .transformed(guide.world);
    if (!guide.authored || std::abs(box.max.y - top) > 1e-6f)
      return -1.f;
    return top;
  };
  const auto low = height();
  if (s->context().writeField(cam.get(), "rotation",
                              x3d::core::SFRotation{0, 0, 1, 1.57079633f}) !=
      sdk::FieldWriteResult::Ok)
    return 1;
  s->tick(.5);
  s->delta();
  const auto high = height();
  std::cout << "Follower lift " << 1000 * (high - low) << " mm, release margin "
            << 1000 * (high - release) << " mm\n";
  return !(low < release && high > release && std::abs(high - .135) < 1e-6 &&
           std::abs(low - .105) < 1e-6);
}
