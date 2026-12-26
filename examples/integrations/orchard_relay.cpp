// Tally apple crates still on the course after one team exchanges carts.
#include "DisPdu.hpp"
#include "x3d/nodes/EspduTransform.hpp"
#include "x3d/sdk.hpp"
#include <iostream>
#include <map>
#include <memory>
#include <string>
#include <variant>
namespace sdk = x3d::sdk;
namespace dis = x3d::runtime::dis;
int main() {
  constexpr auto carts = R"(<X3D profile="Full" version="4.1"><Scene>
    <EspduTransform DEF="Red" networkMode="networkWriter" entityID="1"
       forceID="1" marking="GALA" description="Early cart">
      <MetadataInteger name="crates" reference="urn:orchard:load" value="6" containerField="metadata"/>
    </EspduTransform>
    <EspduTransform DEF="Spare" networkMode="networkWriter" entityID="2"
       forceID="1" marking="GALA" description="Return cart" enabled="false">
      <MetadataInteger name="crates" reference="urn:orchard:load" value="3" containerField="metadata"/>
    </EspduTransform>
    <EspduTransform networkMode="networkWriter" entityID="3" forceID="2" marking="GALA">
      <MetadataInteger name="crates" reference="urn:orchard:load" value="8" containerField="metadata"/>
    </EspduTransform>
  </Scene></X3D>)";
  auto log = std::make_shared<dis::LoopbackNetwork>();
  sdk::SessionOptions options;
  options.disNetwork = log;
  auto relay = sdk::RuntimeSession::create(
      sdk::parseDocument(carts, sdk::Encoding::XML), options);
  std::map<int, int> load;
  for (const auto &node : relay->scene().rootNodes) {
    const auto &cart = dynamic_cast<const x3d::nodes::EspduTransform &>(*node);
    load[cart.getEntityID()] =
        sdk::readField<x3d::core::MFInt32>(*cart.getMetadata(), "value")
            .value()
            .at(0);
  }
  relay->tick(0);
  const auto &defs = relay->scene().defs;
  if (log->sent({}).size() != 4 ||
      relay->context().writeField(defs.at("Red").get(), "enabled", false) !=
          sdk::FieldWriteResult::Ok ||
      relay->context().writeField(defs.at("Spare").get(), "enabled", true) !=
          sdk::FieldWriteResult::Ok)
    return 1;
  relay->tick(1);
  std::map<int, int> teams;
  int returns = 0;
  for (const auto &item : log->sent({})) {
    if (const auto *cart = std::get_if<dis::EntityStatePdu>(&item.body);
        cart && cart->marking == "GALA" && cart->forceId == 1) {
      if (cart->appearance & dis::kAppearanceDeactivated) {
        teams.erase(cart->entity.entity);
        ++returns;
      } else
        teams[cart->entity.entity] = load.at(cart->entity.entity);
    }
  }
  const auto title =
      sdk::readField<std::string>(*defs.at("Spare"), "description").value();
  std::cout << title << " carries " << teams.at(2) << " Gala crates, "
            << returns << " cart retired\n";
  return teams.size() != 1 || teams.at(2) != 3 || returns != 1 ||
         title != "Return cart";
}
