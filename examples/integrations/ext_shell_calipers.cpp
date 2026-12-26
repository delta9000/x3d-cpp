// Measure a shell on a tenfold enlargement with two tracked caliper jaws.
#include "x3d/ext.hpp"
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <optional>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;

int main() {
  auto model = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <ExternProtoDeclare name="Jaw" url='"urn:x3d-cpp-gen:ext:TrackedDeviceSensor:1"'>
        <field name="device" type="SFString" accessType="initializeOnly"/>
      </ExternProtoDeclare>
      <ProtoInstance DEF="Hinge" name="Jaw"><fieldValue name="device" value="A"/></ProtoInstance>
      <ProtoInstance DEF="Lip" name="Jaw"><fieldValue name="device" value="B"/></ProtoInstance>
    </Scene></X3D>)",
      sdk::Encoding::XML, "", ext::install({})));
  auto sensor = [&](const char *name) {
    return std::dynamic_pointer_cast<ext::TrackedDeviceSensor>(
        model->scene().resolve(name));
  };
  const auto hinge = sensor("Hinge"), lip = sensor("Lip");
  if (!hinge || !lip || !model->document().protoWarnings.empty())
    return 1;
  auto input = ext::installCaveInput(model->scene(), model->context());
  ext::RoomFrame frame;
  frame.valid = true;
  frame.roomFromWorld =
      sdk::Mat4::translation({1, 0, 0}) * sdk::Mat4::scale({10, 10, 10});
  frame.devices = {{"B", true, {{1.3f, 0.4f, 0}}, {}},
                   {"A", true, {{1, 0, 0}}, {}}};
  auto spanMm = [&](double time) -> std::optional<double> {
    input->submit(frame);
    model->tick(time);
    if (!hinge->getIsActive() || !lip->getIsActive())
      return {};
    const auto a = hinge->getPosition_changed(), b = lip->getPosition_changed();
    return 1000 * std::hypot(b.x - a.x, b.y - a.y, b.z - a.z);
  };
  const auto width = spanMm(1);
  if (!width || !input->warnings().empty())
    return 1;
  // A partial snapshot leaves a stale coordinate available for the lost jaw.
  const auto last = lip->getPosition_changed();
  frame.devices.erase(frame.devices.begin());
  if (spanMm(2) || lip->getPosition_changed() != last ||
      input->warnings().size() != 1 || input->warnings()[0].node != lip.get())
    return 1;
  std::cout << "Shell width " << *width << " mm, lost jaws "
            << input->warnings().size() << '\n';
  return !(std::abs(*width - 50) < 1e-4 && hinge->getIsActive());
}
