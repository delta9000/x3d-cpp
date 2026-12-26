// A replay official arms a side view of a springboard. Count the
// frames consumed between switching views and the ready indication.
#include "x3d/sdk.hpp"
#include <iostream>
#include <string>
namespace sdk = x3d::sdk;
using namespace x3d::core;
int main() {
  constexpr auto pool = R"(<X3D profile="Full" version="4.1"><Scene>
   <Viewpoint DEF="Deck" position="0 1 8"/>
   <Viewpoint DEF="Side" position="5 3 0" orientation="0 1 0 1.570796"/>
   <Anchor DEF="Replay" url='"#Side"' load="false" description="Side angle">
    <Shape><Box/></Shape>
   </Anchor>
   <LoadSensor DEF="Judge" description="Entry replay" enabled="false">
     <MetadataInteger containerField="metadata" name="rate" reference="urn:diving:frames" value="50">
       <MetadataString containerField="metadata" name="unit" reference="urn:diving:clock" value='"fps"'/>
     </MetadataInteger>
     <Anchor USE="Replay" containerField="children"/>
   </LoadSensor>
 </Scene></X3D>)";
  auto s =
      sdk::RuntimeSession::create(sdk::parseDocument(pool, sdk::Encoding::XML));
  auto &ctx = s->context();
  const auto &defs = s->scene().defs;
  auto judge = defs.at("Judge");
  auto rate = sdk::readField<SFNode>(*judge, "metadata").value();
  auto unit = sdk::readField<SFNode>(*rate, "metadata").value();
  if (sdk::readField<MFString>(*unit, "value").value().at(0) != "fps")
    return 1;
  auto fps = sdk::readField<MFInt32>(*rate, "value").value().at(0);
  auto loaded = [&]() {
    return sdk::readField<bool>(*judge, "isLoaded").value();
  };
  s->tick(0);
  if (ctx.writeField(judge.get(), "enabled", true) != sdk::FieldWriteResult::Ok)
    return 2;
  s->tick(.5);
  if (loaded() || ctx.boundViewpoint() != defs.at("Deck").get())
    return 3;
  if (ctx.postEvent(defs.at("Side").get(), "set_bind", true) !=
      sdk::FieldWriteResult::Ok)
    return 4;
  int frames = 0;
  while (!loaded() && frames < 5) {
    s->tick(1. + frames++ / double(fps));
  }
  auto ready = sdk::readField<double>(*judge, "loadTime").value();
  auto bound = sdk::readField<double>(*defs.at("Side"), "bindTime").value();
  std::cout << "Side bound at " << bound << " s, ready at " << ready
            << " s, delay of " << frames - 1 << " frame\n";
  return !(loaded() && bound == 1 && ready == 1.02 && frames == 2);
}
