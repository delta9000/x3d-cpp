// Audit an exhibit's room-fixed caption rail. A duplicate parent offset
// introduced during set dressing shifts the strip away from its mounting.
#include "x3d/ext.hpp"
#include "x3d/sdk.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <vector>

namespace sdk = x3d::sdk;
namespace ext = x3d::ext;

int main() {
  auto exhibit = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Full" version="4.0"><Scene>
      <ExternProtoDeclare name="Rail" url='"urn:x3d-cpp-gen:ext:RoomGroup:1"'>
        <field name="children" type="MFNode" accessType="inputOutput"/>
      </ExternProtoDeclare>
      <Group><ProtoInstance name="Rail" DEF="Fixed">
        <fieldValue name="children">
          <Transform translation="0 1.2 -2"><Shape><Box size="1 .1 .01"/></Shape></Transform>
        </fieldValue>
      </ProtoInstance></Group>
      <Transform translation="0 .05 0">
        <ProtoInstance name="Rail" USE="Fixed"/>
      </Transform>
    </Scene></X3D>)",
      sdk::Encoding::XML, "", ext::install({})));
  auto input = ext::installCaveInput(exhibit->scene(), exhibit->context());
  ext::RoomFrame room;
  room.valid = true;
  room.roomFromWorld =
      sdk::Mat4::translation({0, 3, 0}) * sdk::Mat4::scale({2, 2, 2});
  input->submit(room);
  exhibit->tick(1);
  auto &warnings = input->warnings();
  if (warnings.size() != 1 ||
      warnings.front().node != exhibit->scene().resolve("Fixed").get() ||
      warnings.front().message.find("transform-free") == std::string::npos)
    return 1;
  const auto frame = exhibit->fullSnapshot();
  std::vector<float> heights;
  for (auto id : frame.added) {
    const auto &item = exhibit->extractor().item(id);
    const auto local = room.roomFromWorld * item.worldTransform;
    heights.push_back(local.transformPoint({0, 0, 0}).y);
  }
  if (heights.size() != 2)
    return 1;
  std::sort(heights.begin(), heights.end());
  const float offset = 1000 * (heights.back() - heights.front());
  std::cout << "Rail height " << heights.front() << " m, duplicate off by "
            << offset << " mm\n";
  return !(std::abs(heights.front() - 1.2) < 1e-5 &&
           std::abs(offset - 100) < 1e-3);
}
