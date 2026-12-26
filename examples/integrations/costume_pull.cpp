// Select garments on one rolling rail. A complete match goes to the stage.
// A single match goes to alterations. Reserve stock is never pulled.
#include "x3d/sdk.hpp"
#include <iostream>
#include <set>
#include <string>
namespace sdk = x3d::sdk;

int main() {
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.0"><Scene>
    <Group DEF="Rail">
      <PickableGroup objectType='"green" "linen" "long"'>
        <Shape><Box DEF="Coat" size=".08 1 .5"/></Shape>
      </PickableGroup>
      <PickableGroup objectType='"green" "silk"'>
        <Transform translation=".2 0 0"><Shape><Box DEF="Cape" size=".08 1 .5"/></Shape></Transform>
      </PickableGroup>
      <PickableGroup objectType='"blue" "linen"'>
        <Transform translation="-.2 0 0"><Shape><Box DEF="Vest" size=".08 .5 .5"/></Shape></Transform>
      </PickableGroup>
      <PickableGroup pickable="false" objectType='"green" "linen"' description="Reserve stock">
        <Transform translation=".4 0 0"><Shape><Box DEF="Spare" size=".08 1 .5"/></Shape></Transform>
      </PickableGroup>
    </Group>
    <PrimitivePickSensor DEF="Stage" description="Ready" objectType='"green" "linen"'
      enabled="true" matchCriterion="MATCH_EVERY" sortOrder="ALL" intersectionType="GEOMETRY">
      <Box DEF="Reach" containerField="pickingGeometry" size="1 .1 .1"/>
      <Group USE="Rail" containerField="pickTarget"/>
    </PrimitivePickSensor>
    <PrimitivePickSensor DEF="Alter" objectType='"green" "linen"'
      matchCriterion="MATCH_ONLY_ONE" sortOrder="ALL" intersectionType="GEOMETRY">
      <Box USE="Reach" containerField="pickingGeometry"/>
      <Group USE="Rail" containerField="pickTarget"/>
    </PrimitivePickSensor>
  </Scene></X3D>)",
                         sdk::Encoding::XML));
  session->tick(0);
  using List = std::set<std::string>;
  auto pull = [&](const char *job) {
    List list;
    auto sensor = session->scene().defs.at(job);
    auto stock =
        sdk::readField<x3d::core::MFNode>(*sensor, "pickedGeometry").value();
    std::cout << job << " received " << stock.size() << " garments";
    for (const auto &garment : stock) {
      list.insert(garment->getDEF());
      std::cout << " " << garment->getDEF();
    }
    std::cout << '\n';
    return list;
  };
  auto ready = pull("Stage"), adjust = pull("Alter");
  return ready != List{"Coat"} || adjust != List{"Cape", "Vest"};
}
