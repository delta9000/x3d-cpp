// A hospital map pins a floor number to the lift lobby. Keep its panel
// horizontal when the viewer rolls and abbreviate the label if it overflows.
#include "x3d/session.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto lobby = R"(<X3D profile="Full" version="4.0"><Scene>
    <Viewpoint DEF="Viewer" position="0 0 5" orientation="0 0 1 1.570796327"
               fieldOfView="1.570796327"/>
    <Transform translation="3 0 0">
      <Billboard axisOfRotation="0 0 0">
        <ScreenGroup>
          <Transform translation="0 0 -0.01">
            <Shape DEF="Panel">
              <Appearance><Material diffuseColor="0.02 0.1 0.25"/></Appearance>
              <Rectangle2D size="128 48"/>
            </Shape>
          </Transform>
          <Shape>
            <Appearance><Material emissiveColor="1 1 1"/></Appearance>
            <Text DEF="Label" string='"LEVEL2"'>
              <ScreenFontStyle pointSize="15" justify='"MIDDLE" "MIDDLE"'/>
            </Text>
          </Shape>
        </ScreenGroup>
      </Billboard>
    </Transform>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(lobby, sdk::Encoding::XML));
  auto &ctx = session->context();
  const auto &feed = session->extractor();
  const auto viewer = session->scene().defs.at("Viewer");
  const auto panel = session->scene().defs.at("Panel");
  const auto label = session->scene().defs.at("Label");
  double time = 0;
  auto measure = [&](float depth, float density, int letters) {
    ctx.setSurface({800, 600, density});
    if (ctx.postEvent(viewer.get(), "set_position",
                      x3d::core::SFVec3f{0, 0, depth}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("viewer move rejected");
    session->tick(time++);
    const auto frame = session->fullSnapshot();
    const auto view = feed.camera().viewMatrix;
    sdk::Aabb card, text;
    for (auto id : frame.added) {
      const auto &item = feed.item(id);
      if (!item.mesh || item.path.empty())
        throw std::runtime_error("missing sign geometry");
      auto &bounds = item.path.back() == panel.get() ? card : text;
      const auto eye = view * item.worldTransform;
      // A 90 degree vertical field puts the focal plane 300 pixels away.
      for (auto vertex : item.mesh->positions) {
        const auto p = eye.transformPoint(vertex);
        if (!(p.z < 0))
          throw std::runtime_error("sign behind viewer");
        bounds.expand({400 - 300 * p.x / p.z, 300 - 300 * p.y / p.z, 0});
      }
    }
    // A quarter turn puts the lobby 3 m below centre in eye space.
    // Each cell of the SDK's monospaced font spans 0.6 em.
    const float margin =
        std::min(text.min.x - card.min.x, card.max.x - text.max.x);
    std::cout << depth << " m, " << density << " px/pt, " << text.size().x
              << " px on " << card.size().x << " px panel, side margin "
              << margin << " px\n";
    if (frame.added.size() != 2 || card.empty || text.empty ||
        !(std::abs(card.size().x - 128) < 0.02f &&
          std::abs(card.size().y - 48) < 0.02f &&
          std::hypot(card.center().x - 400,
                     card.center().y - 300 + 900 / depth) < 0.02f &&
          std::abs(text.size().x - letters * 15 * 0.6f * density) < 0.02f &&
          std::abs(text.center().x - 400) < 0.02f && text.min.y >= card.min.y &&
          text.max.y <= card.max.y))
      throw std::runtime_error("wrong sign placement or type size");
    return margin;
  };
  // Reserve eight pixels at both ends. Increased density changes the
  // lettering even though the panel keeps its pixel dimensions.
  if (!(measure(5, 1, 6) >= 8 && measure(15, 1, 6) >= 8 &&
        measure(15, 2, 6) >= 8 && measure(15, 2.5f, 6) < 0))
    throw std::runtime_error("missed label overflow");
  if (ctx.postEvent(label.get(), "set_string", x3d::core::MFString{"L2"}) !=
          sdk::FieldWriteResult::Ok ||
      !(measure(15, 2.5f, 2) >= 8))
    throw std::runtime_error("abbreviation failed to fit");
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Wayfinding: " << error.what() << '\n';
  return 1;
}
