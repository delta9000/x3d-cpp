// Let a snowman try on a hat, keeping the last good model if parsing fails.
#include "QuickJsBackend.hpp"
#include "X3DParse.hpp"
#include "x3d/sdk.hpp"

#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Sphere/></Shape>
    <Transform translation='0 1.5 0'><Shape><Sphere radius='0.6'/></Shape></Transform>
    <Script DEF='Wardrobe' directOutput='true'>
      <field name='tryHat' type='SFString' accessType='inputOnly'/>
      <![CDATA[ecmascript:
        var hat;
        function tryHat(model) {
          var s = Browser.currentScene, next;
          if (model) {
            try {
              var xml = "<Transform translation='0 2.2 0'><Shape>" + model +
                        "</Shape></Transform>";
              next = Browser.createX3DFromString(xml).rootNodes[0];
            } catch (e) {
              if (e.code !== X3DException.SAI_INVALID_X3D) throw e;
              Browser.description = "invalid hat";
              return;
            }
          }
          if (hat) s.removeRootNode(hat);
          if (next) s.addRootNode(next);
          hat = next;
          Browser.description = hat ? "dressed" : "bare";
        }
      ]]>
    </Script>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  options.scripts.sceneFactory = x3d::codec::makeStringSceneFactory();
  auto yard = sdk::RuntimeSession::create(std::move(doc), options);
  yard->tick(0);
  auto &ctx = yard->context();
  int t = 0;
  auto fit = [&](std::string model, std::size_t shapes, std::string expected) {
    if (ctx.postEvent(yard->scene().resolve("Wardrobe").get(), "tryHat",
                      model) != sdk::FieldWriteResult::Ok)
      return false;
    yard->tick(++t);
    const auto frame = yard->fullSnapshot();
    std::cout << ctx.browser().description() << ", " << frame.added.size()
              << " shapes\n";
    return !frame.truncated && frame.added.size() == shapes &&
           ctx.browser().description() == expected;
  };
  if (!fit("<Cone bottomRadius='0.5' height='0.6'/>", 3, "dressed") ||
      !fit("<Beanie/>", 3, "invalid hat") || !fit("", 2, "bare"))
    return 1;
}
