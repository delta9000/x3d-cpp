// Estimate a meteor wake's width from a synthetic all-sky camera crop.
// Positions and one-sigma widths are in kilometres. The apparent field
// is 90 degrees square, so focal length is half the sensor width.
#include "SplatProjection.hpp"
#include "x3d/sdk.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>
#include <vector>

namespace sdk = x3d::sdk;

int main() try {
  constexpr auto exposure = R"(<X3D profile="Full" version="4.1"><Scene>
    <GaussianSplats positions="-4 0 -100  0 0 -100  4 0 -100  101 0 -100  0 0 4"
      scales="1 .1 .1  1 .1 .1  1 .1 .1  1 .1 .1  1 .1 .1"
      orientations="0 0 0 1  0 0 0 1  0 0 0 1  0 0 0 1  0 0 0 1"
      opacities=".5 .8 .7 .4 .9"
      sphericalHarmonicsDegree0Coef0="0 0 0  0 0 0  0 0 0  0 0 0  0 0 0"/>
  </Scene></X3D>)";
  auto session = sdk::RuntimeSession::create(
      sdk::parseDocument(exposure, sdk::Encoding::XML));
  // The legacy 4.0 camera viewer cannot display splats.
  if (sdk::requiredVersion(session->scene()) != sdk::X3DVersion{4, 1} ||
      sdk::versionUsesAbove(session->scene(), {4, 0}).empty())
    throw std::runtime_error("missing viewer version constraint");
  const auto snapshot = session->fullSnapshot();
  if (snapshot.truncated || snapshot.added.size() != 1)
    throw std::runtime_error("missing exposure");
  const auto &item = session->extractor().item(snapshot.added.front());
  if (!item.mesh || !item.mesh->splats || item.mesh->splats->count() != 5)
    throw std::runtime_error("incomplete samples");
  auto lens = sdk::Mat4::identity();
  constexpr float nearPlane = 1, farPlane = 200;
  lens.m[10] = -(farPlane + nearPlane) / (farPlane - nearPlane);
  lens.m[11] = -1;
  lens.m[14] = -2 * nearPlane * farPlane / (farPlane - nearPlane);
  lens.m[15] = 0;

  for (int pixels : {1000, 2000}) {
    const auto image = x3d::runtime::extract::projectSplats(
        {&item}, sdk::Mat4::identity(), lens, pixels, pixels);
    // A sample behind the eye vanishes. A clipped wing still reaches the
    // sensor.
    if (image.size() != 4)
      throw std::runtime_error("unexpected visible footprint count");
    const double metresPerPixel = 100000.0 / (pixels / 2);
    int centres = 0;
    double minX = pixels, maxX = 0, raw = 0, corrected = 0;
    for (const auto &p : image) {
      if (p.x >= pixels) {
        if (!(p.x - p.radius < pixels))
          throw std::runtime_error("disjoint wing");
        continue;
      }
      ++centres;
      minX = std::min(minX, double(p.x));
      maxX = std::max(maxX, double(p.x));
      // Invert the 2-D precision matrix. The SDK adds 0.3 px^2 along
      // both axes as a raster filter before taking its inverse.
      const double variance =
          p.conicA / (p.conicA * p.conicC - p.conicB * p.conicB);
      raw = std::sqrt(variance) * metresPerPixel;
      corrected = std::sqrt(variance - .3) * metresPerPixel;
      if (!(std::abs(corrected - 100) < .001 && raw > 110))
        throw std::runtime_error("unexpected vertical dispersion");
    }
    const double length = (maxX - minX) * metresPerPixel;
    if (centres != 3 || !(std::abs(length - 8000) < .1))
      throw std::runtime_error("incorrect track length");
    std::cout << pixels << " px, " << centres << " centres, " << length
              << " m track, sigma " << raw << " m, corrected " << corrected
              << " m\n";
  }
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
