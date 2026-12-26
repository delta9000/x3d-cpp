// How much terrain does a physical 12 cm ruler cover on a zoomable map?
#include "x3d/ext.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <string>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;

int main() {
  auto map = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <ExternProtoDeclare name="Zoom" url='"urn:x3d-cpp-gen:ext:RoomFrameSensor:1"'>
        <field name="scale_changed" type="SFVec3f" accessType="outputOnly"/>
      </ExternProtoDeclare>
      <ProtoInstance name="Zoom" DEF="Lens"/>
      <Transform DEF="Ruler"><Shape><Box size=".12 .01 .001"/></Shape></Transform>
      <ROUTE fromNode="Lens" fromField="scale_changed" toNode="Ruler" toField="set_scale"/>
    </Scene></X3D>)",
      sdk::Encoding::XML, "", ext::install({})));
  const auto lens = std::dynamic_pointer_cast<ext::RoomFrameSensor>(
      map->scene().resolve("Lens"));
  if (!lens || !map->document().protoWarnings.empty())
    return 1;
  auto input = ext::installCaveInput(map->scene(), map->context());
  auto zoom = [&](float x, float y, float z, double time) {
    ext::RoomFrame sample;
    sample.valid = true;
    sample.roomFromWorld = sdk::Mat4::scale({x, y, z});
    input->submit(sample);
    map->tick(time);
    map->fullSnapshot();
    return map->extractor().sceneWorldBounds().size().x;
  };
  // Small floating-point deviations around 1:500 are averaged.
  const auto town = zoom(.002f, .002001f, .001999f, 1);
  if (!lens->getIsActive() || !input->warnings().empty())
    return 1;
  const auto stretched = zoom(.002f, .0022f, .002f, 2);
  const auto &warnings = input->warnings();
  if (lens->getIsActive() || warnings.size() != 1 || warnings.front().node ||
      warnings.front().message.find("non-uniform") == std::string::npos)
    return 1;
  const auto street = zoom(.01f, .01f, .01f, 3);
  std::cout << "Town " << town << " m, rejected stretch held " << stretched
            << " m, street " << street << " m\n";
  return !(std::abs(town - 60) < 1e-4 && stretched == town &&
           std::abs(street - 12) < 1e-4 && lens->getIsActive() &&
           input->warnings().empty());
}
