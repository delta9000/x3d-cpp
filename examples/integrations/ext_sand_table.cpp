// A sand table uses a stationary stylus on hosts without live tracking.
// Compare the portable PROTO with the versioned native implementation.
#include "x3d/ext.hpp"
#include "x3d/sdk.hpp"
#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;

int main() {
  auto library = sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <ProtoDeclare name="Rest">
      <ProtoInterface><field name="position_changed" type="SFVec3f" accessType="outputOnly"/></ProtoInterface>
      <ProtoBody><Group/></ProtoBody>
    </ProtoDeclare>
  </Scene></X3D>)",
                                    sdk::Encoding::XML);
  int fallbacks = 0;
  // With X3D 4.0 the resolver may receive one candidate per call.
  auto resolver = ext::install(
      [&](const std::vector<std::string> &urls, const std::string &)
          -> std::shared_ptr<x3d::runtime::ProtoDeclaration> {
        if (!urls.empty() && urls.back() == "table.x3d#Rest") {
          ++fallbacks;
          return library.scene.findProto("Rest");
        }
        return nullptr;
      });
  auto scene = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <ExternProtoDeclare name="Pen" url='"urn:x3d-cpp-gen:ext:TrackedDeviceSensor:1" "table.x3d#Rest"'>
        <field name="position_changed" type="SFVec3f" accessType="outputOnly"/>
      </ExternProtoDeclare>
      <ExternProtoDeclare name="OldPen" url='"urn:x3d-cpp-gen:ext:TrackedDeviceSensor" "table.x3d#Rest"'>
        <field name="position_changed" type="SFVec3f" accessType="outputOnly"/>
      </ExternProtoDeclare>
      <ProtoInstance name="Pen" DEF="Live"/>
      <ProtoInstance name="OldPen" DEF="Resting"/>
      <Transform DEF="Tip" translation=".1 0 0"/>
      <Transform DEF="Spare" translation=".1 0 0"/>
      <ROUTE fromNode="Live" fromField="position_changed" toNode="Tip" toField="set_translation"/>
      <ROUTE fromNode="Resting" fromField="position_changed" toNode="Spare" toField="set_translation"/>
    </Scene></X3D>)",
      sdk::Encoding::XML, "", resolver));
  for (const auto &warning : scene->document().protoWarnings)
    std::cerr << warning.detail << "\n";
  if (fallbacks != 1 || !scene->document().protoWarnings.empty() ||
      !scene->scene().resolve("Resting") ||
      scene->scene().resolve("Resting")->nodeTypeName() != "Group")
    return 1;
  auto input = ext::installCaveInput(scene->scene(), scene->context());
  ext::RoomFrame frame;
  frame.valid = true;
  frame.devices.push_back({"HEAD", true, {{.45f, 0, 0}}, {}});
  input->submit(frame);
  scene->tick(1);
  auto x = [&](const char *name) {
    return sdk::readField<x3d::core::SFVec3f>(*scene->scene().defs.at(name),
                                              "translation")
        .value()
        .x;
  };
  const float stroke = 100 * (x("Tip") - x("Spare"));
  std::cout << "Live stroke " << stroke << " cm, inactive pens " << fallbacks
            << '\n';
  return !(std::abs(stroke - 35) < 1e-4 && x("Spare") == .1f);
}
