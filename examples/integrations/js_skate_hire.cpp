// Settle returns and hires together so a pair can go straight back on the ice.
#include "QuickJsBackend.hpp"
#include "x3d/sdk.hpp"

#include <iostream>
#include <memory>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  auto doc = sdk::parseDocument(R"(<X3D profile='Full' version='4.0'><Scene>
    <Shape><Text DEF='Sign'/></Shape>
    <Script DEF='Counter' mustEvaluate='false'>
      <field name='hire' type='SFInt32' accessType='inputOnly'/>
      <field name='bringBack' type='SFInt32' accessType='inputOnly'/>
      <field name='message' type='MFString' accessType='outputOnly'/>
      <![CDATA[ecmascript:
        var rack = 3, demand = 0, returns = 0, batch = 0;
        function hire(n) { demand += n; }
        function bringBack(n) { returns += n; }
        function eventsProcessed() {
          rack += returns;
          var issued = Math.min(demand, rack);
          rack -= issued;
          message = new MFString("Batch " + (++batch), issued + " issued",
                                 (demand - issued) + " short", rack + " left");
          returns = demand = 0;
        }
      ]]>
    </Script>
    <ROUTE fromNode='Counter' fromField='message' toNode='Sign' toField='set_string'/>
  </Scene></X3D>)",
                                sdk::Encoding::XML);
  sdk::SessionOptions options;
  options.scripts.engines.push_back(
      std::make_shared<x3d::runtime::QuickJsBackend>());
  auto rink = sdk::RuntimeSession::create(std::move(doc), options);
  rink->tick(0);
  auto *desk = rink->scene().defs.at("Counter").get();
  auto &ctx = rink->context();
  int t = 0;
  const auto settle = [&](int hire, int returned,
                          x3d::core::MFString expected) {
    if (ctx.postEvent(desk, "hire", hire) != sdk::FieldWriteResult::Ok ||
        ctx.postEvent(desk, "bringBack", returned) != sdk::FieldWriteResult::Ok)
      return false;
    rink->tick(++t);
    const auto sign = sdk::readField<x3d::core::MFString>(
                          *rink->scene().resolve("Sign"), "string")
                          .value();
    for (const auto &line : sign)
      std::cout << line << "  ";
    std::cout << "pairs\n";
    return sign == expected;
  };
  if (!settle(3, 0, {"Batch 1", "3 issued", "0 short", "0 left"}) ||
      !settle(3, 2, {"Batch 2", "2 issued", "1 short", "0 left"}) ||
      !settle(1, 3, {"Batch 3", "1 issued", "0 short", "2 left"}))
    return 1;
}
