// Align a planetarium's dawn panorama with the diffuse light on a model moon.
// A red sector on the right wall and uniform blue sky isolate two checks.
#include "EnvironmentLight.hpp"
#include "x3d/session.hpp"

#include <cmath>
#include <exception>
#include <iostream>
#include <numbers>
#include <stdexcept>

namespace sdk = x3d::sdk;
namespace extract = x3d::runtime::extract;

int main() try {
  constexpr auto dome = R"(<X3D profile="Full" version="4.1"><Scene>
    <Transform rotation="0 1 0 1.570796327">
      <TextureBackground>
        <PixelTexture DEF="Night" containerField="frontTexture" image="1 1 3 0x000080"/>
        <PixelTexture USE="Night" containerField="backTexture"/>
        <PixelTexture USE="Night" containerField="leftTexture"/>
        <PixelTexture DEF="Dawn" containerField="rightTexture" image="1 1 3 0xff0080"/>
        <PixelTexture USE="Night" containerField="topTexture"/>
        <PixelTexture USE="Night" containerField="bottomTexture"/>
      </TextureBackground>
      <EnvironmentLight>
        <ComposedCubeMapTexture DEF="Sky" containerField="diffuseTexture">
          <PixelTexture USE="Night" containerField="frontTexture"/>
          <PixelTexture USE="Night" containerField="backTexture"/>
          <PixelTexture USE="Night" containerField="leftTexture"/>
          <PixelTexture USE="Dawn" containerField="rightTexture"/>
          <PixelTexture USE="Night" containerField="topTexture"/>
        </ComposedCubeMapTexture>
      </EnvironmentLight>
    </Transform>
    <Shape><Appearance><PhysicalMaterial metallic="0"/></Appearance><Sphere/></Shape>
  </Scene></X3D>)";
  auto session =
      sdk::RuntimeSession::create(sdk::parseDocument(dome, sdk::Encoding::XML));
  auto &feed = session->extractor();
  session->tick(0);
  session->fullSnapshot();
  const auto sky = feed.background();
  const auto dawn = sky.orientation.transformDirection({1, 0, 0});
  if (!sky.hasPanorama() || sky.right.inlinePixels.data.at(0) != 255 ||
      sky.right.inlinePixels.data.at(2) != 128 || !(dawn.z < -0.99999f))
    throw std::runtime_error("dawn sector misaligned");

  // The visible sky is complete. The light still lacks its nadir face.
  const auto partial = feed.environmentLights().at(0);
  if (partial.diffuseTexture.cubeFaces.size() != 6 ||
      extract::irradianceCoefficients(partial))
    throw std::runtime_error("expected six face slots and no irradiance");
  std::cout << "Five lighting faces, panorama visible, diffuse light pending\n";
  const auto &defs = session->scene().defs;
  if (session->context().postEvent(defs.at("Sky").get(), "set_bottomTexture",
                                   defs.at("Night")) !=
      sdk::FieldWriteResult::Ok)
    throw std::runtime_error("nadir patch rejected");
  session->tick(1);
  session->delta();
  const auto light = feed.environmentLights().at(0);
  const auto coefficients = extract::irradianceCoefficients(light).value();
  const auto sample = [&](x3d::core::SFVec3f normal) {
    return extract::evalIrradiance(coefficients,
                                   extract::irradianceDirection(light, normal));
  };
  const auto facing = sample({0, 0, -1});
  const auto away = sample({0, 0, 1});

  // Exact cosine-weighted fraction for a centred square of side 2 at
  // distance 1. Allow for the nine-term spherical harmonic approximation.
  const double square = 4 * std::atan(1 / std::numbers::sqrt2) /
                        (std::numbers::pi * std::numbers::sqrt2);
  const double blue = std::pow((128. / 255 + 0.055) / 1.055, 2.4);
  std::cout << "Six lighting faces, irradiance / pi toward and away from dawn"
            << "\nRed " << facing.x << " and " << away.x << "\nBlue "
            << facing.z << " and " << away.z << '\n';
  if (!(std::abs(facing.x - square) < 0.03 && away.x < 0.03 &&
        std::abs(facing.z - blue) < 0.001 && std::abs(away.z - blue) < 0.001))
    throw std::runtime_error("dome lighting failed calibration");
  return 0;
} catch (const std::exception &e) {
  std::cerr << "Sky dome: " << e.what() << '\n';
  return 1;
}
