// Recover distances to the cup on a rotated, stretched practice mat.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Transform DEF='Mat' translation='3 0 -2' scale='2 1 1' rotation='0 1 0 1.570796327'>
      <Shape><Box size='1 0.01 1'/></Shape>
    </Transform>
    <WorldInfo><MetadataInteger DEF='Miss' name='distanceMillimetres'/></WorldInfo>
    <Script DEF='Replay'>
      <field name='shots' type='MFVec3f' accessType='initializeOnly'
             value='3 0 -2, 3 0 -1.85, 3.15 0 -2, 3.3 0 -1.2'/>
      <field name='mm' type='MFInt32' accessType='outputOnly'/>
      <![CDATA[ecmascript:
        function initialize() {
          var t = Browser.currentScene.getNamedNode("Mat");
          var m = new X3DMatrix4();
          m.setTransform(t.translation,t.rotation,t.scale);
          var local = m.inverse();
          mm = shots.map(p => Math.round(1000 * local.multVecMatrix(p).length()));
        }
      ]]>
    </Script>
    <ROUTE fromNode='Replay' fromField='mm' toNode='Miss' toField='set_value'/>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  auto replay = sdk::RuntimeSession::create(std::move(doc), options);
  // The quarter turn puts the doubled axis along world Z. The final miss
  // measures 300 by 400 mm on the mat, a 3-4-5 triangle.
  const auto misses = sdk::readField<x3d::core::MFInt32>(
                          *replay->scene().resolve("Miss"), "value")
                          .value();
  int close = 0;
  for (int d : misses) {
    std::cout << d << " mm from cup\n";
    if (d <= 100)
      ++close;
  }
  std::cout << close << " within 100 mm\n";
  if (misses != x3d::core::MFInt32{0, 75, 150, 500} || close != 2)
    return 1;
}
