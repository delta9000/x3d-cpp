// Find the pane angle at which a red sign reflects into a shopper's eyes.
// A synthetic street panorama has a single colour per compass direction.
#include "EnvironmentLight.hpp"
#include "Texture3D.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

namespace {
constexpr auto shop = R"(<X3D profile="Full" version="4.0"><Scene>
  <Transform DEF="Pane"><Shape>
    <Appearance>
      <ImageCubeMapTexture url='"preview.dds" "street.dds"'/>
      <TextureTransform3D rotation="0 1 0 1.570796327"/>
    </Appearance>
    <Rectangle2D size="2 1.6"/>
  </Shape></Transform>
</Scene></X3D>)";

void inspect(bool checkLayers) {
  sdk::SessionOptions options;
  options.textureResolver = [checkLayers](const std::string &url) {
    // The preview decodes successfully as a flat image. The street map
    // contains front, back, left, right, top and bottom in that order.
    sdk::TexturePixels pixels{1, 1, {64, 64, 64, 255}};
    if (url == "street.dds") {
      pixels.layers = 6;
      pixels.rgba = {255, 0,  0,  255, 80,  80,  80,  255, 44, 50, 41, 255,
                     16,  32, 52, 255, 128, 200, 255, 255, 22, 24, 31, 255};
    } else if (url != "preview.dds") {
      return sdk::TexturePixelResult::makeFailed();
    }
    if (checkLayers && pixels.layers != 6)
      return sdk::TexturePixelResult::makeFailed();
    return sdk::TexturePixelResult::makeReady(std::move(pixels));
  };
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(shop, sdk::Encoding::XML), std::move(options));
  session->tick(0);
  const auto frame = session->fullSnapshot();
  if (frame.truncated || frame.added.size() != 1)
    throw std::runtime_error("missing window");
  const auto id = frame.added.front();
  const auto &feed = session->extractor();
  const auto ref = feed.item(id).material.textures.at(0);
  const auto faces = extract::cubeFacesOf(ref);
  if (!checkLayers) {
    if (!ref.resolvedPixels.ready() || ref.resolvedUrl != "preview.dds" ||
        faces)
      throw std::runtime_error("expected a decoded preview without cube faces");
    std::cout << "Flat preview selected, reflection unavailable\n";
    return;
  }
  if (!faces || ref.resolvedUrl != "street.dds")
    throw std::runtime_error("missing street panorama");

  auto *pane = session->scene().defs.at("Pane").get();
  int tick = 0;
  const auto scan = [&](int degrees, int expectedRed) {
    const float angle = degrees * std::numbers::pi_v<float> / 180;
    if (session->context().postEvent(pane, "set_rotation",
                                     x3d::core::SFRotation{0, 1, 0, angle}) !=
        sdk::FieldWriteResult::Ok)
      throw std::runtime_error("pane alignment failed");
    session->tick(++tick);
    const auto delta = session->delta();
    if (delta.replacement || delta.updatedTransform.size() != 1 ||
        delta.updatedTransform.front() != id)
      throw std::runtime_error("missing rotation update");

    // Reflect the -Z sightline about the pane, then apply the panorama's
    // quarter turn. The reflected ray turns twice as far as the pane.
    const auto n = feed.item(id).worldTransform.transformDirection({0, 0, 1});
    const x3d::core::SFVec3f ray{2 * n.z * n.x, 0, 2 * n.z * n.z - 1};
    const auto d =
        extract::cubeLookupDirection(ref, nullptr, ray, sdk::Mat4::identity());
    const auto bearing = std::atan2(d.x, d.z) * 180 / std::numbers::pi;
    const int face = d.x > std::abs(d.z) ? 3 : (d.z > 0 ? 1 : 0);
    const int red = faces->at(face).rgba.at(0);
    std::cout << degrees << " deg pane, " << bearing << " deg map bearing, red "
              << red << "/255\n";
    if (!(std::abs(bearing - (90 + 2 * degrees)) < 1e-4 && red == expectedRed))
      throw std::runtime_error("unexpected street reflection");
  };
  scan(-23, 80);
  scan(-22, 16);
  scan(22, 16);
  scan(23, 255);
}
} // namespace

int main() try {
  inspect(false);
  inspect(true);
  return 0;
} catch (const std::exception &error) {
  std::cerr << "Shop window failed: " << error.what() << '\n';
  return 1;
}
