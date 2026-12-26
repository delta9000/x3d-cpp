// One desk issues a locker number, a second script posts a pickup notice.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Script DEF='Clerk' directOutput='true'>
      <field name='locker' type='SFInt32' accessType='inputOnly'/>
      <field name='refresh' type='SFBool' accessType='outputOnly'/>
      <![CDATA[ecmascript:
        var inventory = "private";
        function locker(n) {
          var s = Browser.currentScene;
          if (n > 0) s.setMetaData("pickup", String(n));
          else if (s.getMetaData("pickup") !== undefined) s.removeMetaData("pickup");
          refresh = true;
        }
      ]]>
    </Script>
    <Script DEF='Lobby'>
      <field name='publish' type='SFBool' accessType='inputOnly'/>
      <![CDATA[ecmascript:
        var revision = 0;
        function publish() {
          var n = Browser.currentScene.getMetaData("pickup");
          if (typeof inventory !== "undefined") throw Error("shared global");
          Browser.description = (++revision) + " / " + (n ? "Locker " + n : "Clear");
        }
      ]]>
    </Script>
    <ROUTE fromNode='Clerk' fromField='refresh' toNode='Lobby' toField='publish'/>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  auto desk = sdk::RuntimeSession::create(std::move(doc), options);
  desk->tick(0);
  auto &ctx = desk->context();
  int tick = 0;
  const auto post = [&](int locker, const std::string &expected) {
    if (ctx.postEvent(desk->scene().resolve("Clerk").get(), "locker", locker) !=
        sdk::FieldWriteResult::Ok)
      return false;
    desk->tick(++tick);
    const auto &notice = ctx.browser().description();
    std::cout << "Notice " << notice << '\n';
    return notice == expected;
  };
  if (!post(23, "1 / Locker 23") || !post(42, "2 / Locker 42") ||
      !post(0, "3 / Clear") || !post(23, "4 / Locker 23"))
    return 1;
}
