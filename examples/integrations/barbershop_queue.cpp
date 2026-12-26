// An offline walk-in board simulates queue updates at a one-chair barbershop.
// Gate clicks on the shop state and expire the estimates after a short shift.
#include "x3d/sdk.hpp"
#include <iostream>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  int clicks = 0, accepted = 0;
  sdk::SessionOptions options;
  options.interaction.anchors = true;
  options.anchorActivationHandler = [&](const sdk::AnchorActivation &a) {
    ++clicks;
    if (sdk::readField<bool>(*a.anchor, "load").value() &&
        sdk::readField<bool>(*a.anchor, "visible").value())
      ++accepted;
  };
  auto board =
      sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.1"><Scene>
 <Anchor DEF="Wait" url='"memory:walkins"' visible="false" load="false"
  autoRefresh="600" autoRefreshTimeLimit="1500" bboxDisplay="true" bboxCenter="1 0 0" bboxSize="2 1 .1">
  <MetadataInteger containerField="metadata" name="clients_ahead" reference="urn:salon:shift" value="4 3 2 1"/>
  <Transform translation="1 0 0"><Shape><Box size="2 1 .1"/></Shape></Transform>
 </Anchor>
</Scene></X3D>)",
                                                     sdk::Encoding::XML),
                                  options);
  auto &ctx = board->context();
  board->tick(0);
  if (!board->fullSnapshot().added.empty())
    return 1;
  const auto sign = board->extractor().boundingBoxDisplays().at(0);
  auto *wait = board->scene().defs.at("Wait").get();
  const auto tag = sdk::readField<SFNode>(*wait, "metadata").value();
  const auto queue = sdk::readField<MFInt32>(*tag, "value").value();
  const double interval = sdk::readField<double>(*wait, "autoRefresh").value();
  const double limit =
      sdk::readField<double>(*wait, "autoRefreshTimeLimit").value();
  ctx.setPointerPresent(true);
  ctx.setPointer({{sign.center.x, 0, sign.size.z + 1}, {0, 0, -1}});
  int t = 0;
  const auto tap = [&]() {
    for (bool down : {true, false}) {
      ctx.setPointerButton(down);
      board->tick(++t);
    }
  };
  tap();
  if (clicks != 1 || accepted != 0)
    return 2;
  for (auto field : {"set_load", "set_visible"})
    if (ctx.postEvent(wait, field, true) != sdk::FieldWriteResult::Ok)
      return 3;
  board->tick(++t);
  tap();
  if (accepted != 1 || interval <= 0)
    return 4;
  double minutes = 0;
  for (unsigned i = 0; i < queue.size() && i * interval <= limit; ++i) {
    board->tick(t + i * interval);
    minutes = queue[i] * interval / 60;
    std::cout << i * interval << " s, wait " << minutes << " min\n";
  }
  return clicks != 2 || minutes != 20;
}
