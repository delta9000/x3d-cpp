// Check a three-hopper spice dispenser. Each request is a total in grams.
#include "QuickJsBackend.hpp"
#include "x3d/session.hpp"

#include <exception>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace sdk = x3d::sdk;

namespace {
constexpr auto recipe = R"(<X3D profile='Full' version='4.0'><Scene>
  <Transform DEF='Scales'/>
  <Script DEF='Recipe'>
    <field name='grams' type='SFInt32' accessType='inputOnly'/>
    <field name='portions' type='SFVec3f' accessType='outputOnly'/>
    <![CDATA[ecmascript:
    function grams(g) {
      if (g <= 0 || g > 1000) return;
      var salt = Math.round(g * 0.5);
      var cumin = Math.round(g * 0.3);
      portions = new SFVec3f(salt, cumin, g - salt - cumin);
    }
    ]]>
  </Script>
  <ROUTE fromNode='Recipe' fromField='portions' toNode='Scales' toField='set_translation'/>
</Scene></X3D>)";

void dispense(bool enabled) {
  sdk::SessionOptions options;
  if (enabled)
    options.scripts.engines.push_back(
        std::make_shared<x3d::runtime::QuickJsBackend>());
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(recipe, sdk::Encoding::XML), options);
  const auto script = session->scene().defs.at("Recipe");
  const auto scales = session->scene().defs.at("Scales");
  session->tick(0);
  double time = 0;
  const auto measure = [&](int grams, int retained, float salt, float cumin,
                           float pepper) {
    if (session->context().postEvent(script.get(), "grams", grams) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("recipe input refused");
    session->tick(++time);
    const auto v =
        sdk::readField<x3d::core::SFVec3f>(*scales, "translation").value();
    if (v.x != salt || v.y != cumin || v.z != pepper ||
        v.x + v.y + v.z != static_cast<float>(retained))
      throw std::runtime_error("incorrect spice mix");
    std::cout << (enabled ? "QuickJS" : "No engine") << " requested " << grams
              << " g, hoppers " << v.x << " + " << v.y << " + " << v.z
              << " g\n";
  };
  if (!enabled) {
    measure(101, 0, 0, 0, 0);
    return;
  }
  measure(101, 101, 51, 30, 20);
  measure(1001, 101, 51, 30, 20);
  measure(250, 250, 125, 75, 50);
}
} // namespace

int main() try {
  dispense(false);
  dispense(true);
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
