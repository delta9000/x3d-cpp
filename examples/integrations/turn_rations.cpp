// A tabletop rules engine knows one command. Pay each turn from the
// host ledger, which survives the Script's periodic reinitialization.
#include "x3d/sdk.hpp"
#include <any>
#include <iostream>
#include <memory>
#include <string>

namespace sdk = x3d::sdk;
using sdk::ScriptHandle;
struct Quartermaster final : sdk::ScriptEngine {
  int ration = 0, stores = 0, turns = 0;
  ScriptHandle load(sdk::X3DNode &node, const std::string &source,
                    sdk::SaiContext &sai) override {
    if (source != "ISSUE")
      return sdk::kInvalidScriptHandle;
    ration = std::any_cast<x3d::core::SFInt32>(sai.getField(&node, "crates"));
    return 1;
  }
  void initialize(ScriptHandle) override {
    stores += ration;
    ++turns;
  }
  void shutdown(ScriptHandle) override { ration = 0; }
  void prepareEvents(ScriptHandle, double) override {}
  void eventsProcessed(ScriptHandle, double) override {}
  void invoke(ScriptHandle, const std::string &, const std::any &,
              x3d::core::X3DFieldType, double) override {}
};

int main() {
  auto ledger = std::make_shared<Quartermaster>();
  sdk::SessionOptions options;
  options.scripts.engines.push_back(ledger);
  auto game = sdk::RuntimeSession::create(
      sdk::parseDocument(R"(<X3D profile="Full" version="4.1"><Scene>
    <Script DEF="Round" autoRefresh="5" autoRefreshTimeLimit="10">
      <field name="crates" type="SFInt32" accessType="inputOutput" value="4"/>
      <![CDATA[ISSUE]]>
    </Script>
  </Scene></X3D>)",
                         sdk::Encoding::XML),
      options);
  game->tick(0);
  auto round = game->scene().defs.at("Round");
  if (ledger->stores != 4 ||
      game->context().writeField(round.get(), "crates",
                                 x3d::core::SFInt32{1}) !=
          sdk::FieldWriteResult::Ok)
    return 1;
  game->tick(4);
  if (ledger->turns != 1 ||
      std::any_cast<x3d::core::SFInt32>(
          game->scene().authorFields->getValue(*round, "crates")) != 1)
    return 2;
  // Reinitialization restores the authored allotment, including at the limit.
  game->tick(5);
  if (ledger->stores != 8)
    return 3;
  game->tick(10);
  game->tick(15);
  std::cout << ledger->turns << " turns supplied " << ledger->stores
            << " crates\n";
  return ledger->turns != 3 || ledger->stores != 12;
}
