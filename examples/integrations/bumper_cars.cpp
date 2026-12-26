// Build a highlight index from a bumper-car ride's contact log.
#include "DisPdu.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <memory>
#include <variant>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
int main() {
  constexpr auto fair = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform DEF="Blue" siteID="3" applicationID="4" entityID="7"
        networkMode="networkWriter" writeInterval="0" linearVelocity="0 0 -2"
        eventSiteID="3" eventApplicationID="4" eventEntityID="8"
        eventNumber="40" collisionType="1">
      <MetadataInteger DEF="Film" containerField="metadata" name="fps" reference="urn:fair:editor" value="30"/>
    </EspduTransform>
  </Scene></X3D>)";
  sdk::SessionOptions options;
  auto log = std::make_shared<dis::LoopbackNetwork>();
  options.disNetwork = log;
  auto clip = sdk::RuntimeSession::create(
      sdk::parseDocument(fair, sdk::Encoding::XML), options);
  clip->tick(0);
  auto &blue = *clip->scene().defs.at("Blue");
  const int fps = sdk::readField<x3d::core::MFInt32>(
                      *clip->scene().defs.at("Film"), "value")
                      .value()
                      .at(0);
  // An authored contact type alone must not add a highlight.
  if (log->sent({}).size() != 1 ||
      sdk::readField<int>(blue, "collisionType") != 1)
    return 1;
  for (int n = 1; n <= 2; ++n) {
    if (clip->context().writeField(&blue, "collisionType", n - 1) !=
        sdk::FieldWriteResult::Ok)
      return 2;
    clip->tick(n * .5);
    const auto &touch = std::get<dis::CollisionPdu>(log->sent({}).at(n).body);
    const auto frame =
        fps * sdk::readField<double>(blue, "collideTime").value();
    std::cout << "Contact " << touch.event.entity << " with car "
              << touch.colliding.entity << " at frame " << frame
              << " moving north at " << touch.velocity.y << " m/s\n";
    if (touch.event != dis::EntityId{3, 4, 40 + n} ||
        touch.colliding != dis::EntityId{3, 4, 8} || touch.type != n - 1 ||
        touch.velocity.y != 2 || frame != 15 * n)
      return 3;
  }
  return log->sent({}).size() != 3;
}
