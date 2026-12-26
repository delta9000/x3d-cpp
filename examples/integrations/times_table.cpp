// A multiplication drill awards a point for each correct card released
// on time. The host uses the link's refresh settings as the round clock.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  constexpr auto cards = R"(<X3D profile="Full" version="4.1"><Scene>
   <Anchor DEF="Card" url='"memory:practice"' autoRefresh="2" autoRefreshTimeLimit="6"
      bboxDisplay="true" bboxCenter="1 0 0" bboxSize="2 1 .1" description="Products">
     <MetadataString name="answers" reference="urn:quiz:decimal" containerField="metadata" value='"21" "35" "19"'>
      <MetadataInteger name="factors" reference="urn:quiz:pairs" containerField="metadata" value="3 7  5 6  4 5"/>
     </MetadataString>
     <Transform translation="1 0 0"><Shape><Box size="2 1 .1"/></Shape></Transform>
   </Anchor>
 </Scene></X3D>)";
  int attempts = 0, late = 0, points = 0;
  double now = 0;
  sdk::SessionOptions opts;
  opts.interaction.anchors = true;
  opts.anchorActivationHandler = [&](const sdk::AnchorActivation &tap) {
    ++attempts;
    auto &card = *tap.anchor;
    if (now >= sdk::readField<double>(card, "autoRefreshTimeLimit").value()) {
      ++late;
      return;
    }
    auto round = static_cast<std::size_t>(
        now / sdk::readField<double>(card, "autoRefresh").value());
    auto text = sdk::readField<SFNode>(card, "metadata").value();
    auto problem = sdk::readField<SFNode>(*text, "metadata").value();
    auto factors = sdk::readField<MFInt32>(*problem, "value").value();
    auto answers = sdk::readField<MFString>(*text, "value").value();
    points += answers.at(round) ==
              std::to_string(factors.at(round * 2) * factors.at(round * 2 + 1));
  };
  auto s = sdk::RuntimeSession::create(
      sdk::parseDocument(cards, sdk::Encoding::XML), opts);
  s->tick(0);
  s->fullSnapshot();
  auto box = s->extractor().boundingBoxDisplays().at(0);
  auto &ctx = s->context();
  ctx.setPointerPresent(true);
  ctx.setPointer({{box.center.x, 0, 1}, {0, 0, -1}});
  for (double release : {1., 3., 6.}) {
    for (bool down : {true, false}) {
      now = down ? release - .25 : release;
      ctx.setPointerButton(down);
      s->tick(now);
    }
  }
  std::cout << attempts << " answers, " << points << " point, " << late
            << " expired\n";
  return attempts != 3 || points != 1 || late != 1;
}
