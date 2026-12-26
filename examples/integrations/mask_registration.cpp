// Retarget a wafer alignment control between two lithography masks.
#include "x3d/sdk.hpp"
#include <any>
#include <array>
#include <cmath>
#include <iostream>

namespace sdk = x3d::sdk;
int main() {
  auto stage = sdk::RuntimeSession::create(sdk::parseDocument(
      R"(<X3D profile="Immersive" version="4.0"><Scene>
        <PositionInterpolator DEF="Dial" key="0 1" keyValue="0 0 0, .000020 0 0"/>
        <Transform DEF="Resist"><Shape><Box size=".1 .1 .001"/></Shape></Transform>
        <Transform DEF="Metal"><Shape><Box size=".1 .1 .001"/></Shape></Transform>
        <ROUTE fromNode="Dial" fromField="value_changed" toNode="Resist" toField="set_translation"/>
      </Scene></X3D>)",
      sdk::Encoding::XML));
  stage->tick(0);
  const auto &defs = stage->scene().defs;
  const auto dial = defs.at("Dial"), a = defs.at("Resist"),
             b = defs.at("Metal");
  using Edit = sdk::SceneEdit;
  Edit cut{Edit::Kind::RemoveRoute, dial, nullptr, "value_changed"};
  cut.to = a;
  cut.toField = "set_translation";
  Edit join = cut;
  join.kind = Edit::Kind::AddRoute;
  join.to = b;
  join.toField = "set_rotation";
  std::array patch{cut, join};
  try {
    stage->editScene(patch);
    return 1;
  } catch (const sdk::SceneEditError &error) {
    if (error.kind != sdk::SceneEditError::Kind::TypeMismatch ||
        error.edit != 1)
      return 1;
  }
  const auto adjust = [&](float fraction, double t) {
    if (stage->context().postEvent(dial, "set_fraction", std::any(fraction)) !=
        sdk::FieldWriteResult::Ok)
      return false;
    stage->tick(t);
    return true;
  };
  const auto position = [](const auto &mask) {
    return sdk::readField<x3d::core::SFVec3f>(*mask, "translation").value().x *
           1e6;
  };
  // Verify the rollback by sending a real command through the original route.
  if (!adjust(.25f, 1) || std::abs(position(a) - 5) > .001 || position(b) != 0)
    return 1;
  patch[1].toField = "set_translation";
  stage->editScene(patch);
  if (!adjust(.75f, 2))
    return 1;
  const double offset = position(b) - position(a);
  const auto live = stage->authored().routes();
  std::cout << "Resist " << position(a) << " um, metal " << position(b)
            << " um, offset " << offset << " um\n";
  return !(live.size() == 1 && live.front().to == b &&
           std::abs(offset - 10) < .001 && std::abs(position(a) - 5) < .001);
}
