// Cycle remote viewing stations. A missing overlay returns to the wide shot.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Viewpoint DEF='Marsh' position='0 5 40'/>
    <Viewpoint DEF='Reeds' position='0 1 12'/>
    <Viewpoint DEF='Nest' position='0 4 6'/>
    <Script DEF='Guide'>
      <field name='advance' type='SFInt32' accessType='inputOnly'/>
      <![CDATA[ecmascript:
        function advance(layer) {
          try {
            Browser.nextViewpoint(layer);
            Browser.description = "watching";
          } catch (e) {
            if (e.code !== X3DException.SAI_INVALID_OPERATION_TIMING) throw e;
            Browser.firstViewpoint(0);
            Browser.description = "overlay absent";
          }
        }
      ]]>
    </Script>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  auto hide = sdk::RuntimeSession::create(std::move(doc), options);
  auto &ctx = hide->context();
  hide->tick(0);
  if (ctx.boundViewpoint() != hide->scene().resolve("Marsh").get())
    return 1;
  struct Station {
    int layer;
    std::string name;
    float height;
  };
  int t = 0;
  for (const auto &stop : std::vector<Station>{{0, "Reeds", 1},
                                               {0, "Nest", 4},
                                               {0, "Marsh", 5},
                                               {0, "Reeds", 1},
                                               {7, "Marsh", 5},
                                               {0, "Reeds", 1}}) {
    if (ctx.postEvent(hide->scene().resolve("Guide").get(), "advance",
                      stop.layer) != sdk::FieldWriteResult::Ok)
      return 1;
    hide->tick(++t);
    const auto *view = ctx.boundViewpoint();
    if (!view || view != hide->scene().resolve(stop.name).get())
      return 1;
    const float height =
        sdk::readField<x3d::core::SFVec3f>(*view, "position").value().y;
    std::cout << view->getDEF() << " at " << height << " m, "
              << ctx.browser().description() << '\n';
    if (height != stop.height ||
        ctx.browser().description() !=
            (stop.layer ? "overlay absent" : "watching"))
      return 1;
  }
}
