// Publish a pump track for an MPEG-4 sports channel. Measure the extra
// riding distance over the rollers for the split-time overlay.
#include "x3d/sdk.hpp"
#include <cmath>
#include <exception>
#include <iostream>
#include <stdexcept>

namespace sdk = x3d::sdk;
using Profile = sdk::Profile;

int main() try {
  const auto track = sdk::parseDocument(R"(#X3D V4.0 utf8
PROFILE MPEG4Interactive
Shape { geometry DEF Rollers ElevationGrid {
  xDimension 6 zDimension 2 xSpacing 2 zSpacing 3
  height [0 1.5 0 0 1.5 0, 0 1.5 0 0 1.5 0]
} }
)",
                                        sdk::Encoding::ClassicVRML);
  const auto general = sdk::fittingProfile(track.scene);
  constexpr Profile channel[] = {Profile::Interchange,
                                 Profile::MPEG4Interactive};
  const auto selected = sdk::fittingProfile(track.scene, channel);
  const auto gaps = sdk::profileShortfalls(track.scene, channel[0]);
  if (general != Profile::Interactive || selected != channel[1] ||
      gaps.size() != 1 || gaps.front().component != "Geometry3D" ||
      gaps.front().level != 3)
    throw std::runtime_error("wrong receiver profile");
  const auto replay = sdk::parseDocument(sdk::JsonWriter{}.writeDocument(track),
                                         sdk::Encoding::JSON);
  if (replay.profile != selected ||
      !sdk::profileShortfalls(replay.scene, *selected).empty())
    throw std::runtime_error("channel profile lost");

  // Follow the centre line midway between the two matching edge profiles.
  const auto &surface = *replay.scene.defs.at("Rollers");
  const auto n = sdk::readField<int>(surface, "xDimension").value();
  const double dx = sdk::readField<float>(surface, "xSpacing").value();
  const auto heights =
      sdk::readField<x3d::core::MFFloat>(surface, "height").value();
  const auto y = [&](int i) {
    return .5 * (heights.at(i) + heights.at(i + n));
  };
  double length = 0;
  for (int i = 1; i < n; ++i)
    length += std::hypot(dx, y(i) - y(i - 1));
  const double extra = (length - (n - 1) * dx) / 8; // 8 m/s along the surface
  std::cout << x3d::runtime::toString(*general) << " by default, "
            << replay.profileName() << " for broadcast, " << length << " m, "
            << 1000 * extra << " ms added\n";
  if (n != 6 || heights.size() != 12 || length != 12 || extra != .25)
    throw std::runtime_error("incorrect split correction");
  return 0;
} catch (const std::exception &e) {
  std::cerr << e.what() << '\n';
  return 1;
}
