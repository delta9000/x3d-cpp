// Patch one tracked beam direction to either of two follow spots.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <DirectionalLight DEF='Stick' on='false'/>
    <SpotLight DEF='Amber' color='1 0.7 0'/>
    <SpotLight DEF='Blue' color='0 0 1'/>
    <Script DEF='Desk' directOutput='true'>
      <field name='selectBeam' type='SFString' accessType='inputOnly'/>
      <![CDATA[ecmascript:
        var patch;
        function selectBeam(name) {
          var scene = Browser.currentScene;
          if (patch) Browser.deleteRoute(patch);
          patch = null;
          if (name !== "park")
            patch = Browser.addRoute(scene.getNamedNode("Stick"), "direction_changed",
                                     scene.getNamedNode(name), "set_direction");
        }
      ]]>
    </Script>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  auto show = sdk::RuntimeSession::create(std::move(doc), options);
  const auto &defs = show->scene().defs;
  show->tick(0);
  int frame = 0;
  const auto aim = [&](std::string name, float x, float amber, float blue) {
    auto &ctx = show->context();
    if (ctx.postEvent(defs.at("Desk").get(), "selectBeam", name) !=
        sdk::FieldWriteResult::Ok)
      return false;
    show->tick(++frame);
    SFVec3f beam{x, 0, -std::sqrt(1 - x * x)};
    if (ctx.postEvent(defs.at("Stick").get(), "set_direction", beam) !=
        sdk::FieldWriteResult::Ok)
      return false;
    show->tick(++frame);
    const auto a =
        sdk::readField<SFVec3f>(*defs.at("Amber"), "direction").value();
    const auto b =
        sdk::readField<SFVec3f>(*defs.at("Blue"), "direction").value();
    std::cout << name << ", horizontal direction cosines " << a.x << " and "
              << b.x << '\n';
    return a.x == amber && b.x == blue;
  };
  return aim("Amber", 0.6f, 0.6f, 0) && aim("Blue", -0.8f, 0.6f, -0.8f) &&
                 aim("park", 0, 0.6f, -0.8f) && aim("Amber", -1, -1, -0.8f)
             ? 0
             : 1;
}
