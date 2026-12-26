// Triangulate synthetic snowfall on two reversed-depth cameras. A flake
// on the convergence plane has zero disparity but a finite distance.
#include "x3d/sdk.hpp"
#include <array>
#include <cmath>
#include <iostream>
namespace sdk = x3d::sdk;
using x3d::core::SFVec3f;

int main() {
  auto rig = sdk::RuntimeSession::create(sdk::parseDocument(R"(
<X3D profile="Full" version="4.0"><Scene>
  <Transform translation="0 0 -.8"><Shape DEF="Flake"><Sphere radius=".0015"/></Shape></Transform>
  <Transform translation="0 0 -1"><Shape USE="Flake"/></Transform>
  <Transform translation="0 0 -1.6"><Shape USE="Flake"/></Transform>
  <Transform translation="0 0 -4"><Shape USE="Flake"/></Transform>
</Scene></X3D>)"));
  auto camera = [](float x) {
    SFVec3f eye{x, 0, 0}, ll{-.5f, -.25f, -1}, lr{.5f, -.25f, -1},
        ul{-.5f, .25f, -1};
    const auto p =
        sdk::reverseOffAxisProjection(eye, ll, lr, ul, .05f, 2, true);
    return sdk::ViewVolume{p * sdk::offAxisView(eye, ll, lr, ul),
                           sdk::ClipDepth::ZeroToOne,
                           sdk::ViewEye{eye, {0, 1, 0}},
                           {1600, 800}};
  };
  if (!rig->setViews(std::array{camera(-.03f), camera(.03f)}))
    return 1;
  rig->tick(0);
  // Matched horizontal coordinates from a rectified pair (pixels).
  struct Match {
    float left, right, depth;
  };
  for (auto pair : std::array{Match{812, 788, .8f}, Match{800, 800, 1},
                              Match{782, 818, 1.6f}, Match{764, 836, 4}}) {
    std::array<float, 2> slope{}, intercept{};
    for (std::size_t i = 0; i < 2; ++i) {
      const float x = i ? pair.right : pair.left;
      const auto cam = rig->context().cameraOf(nullptr, i);
      const auto ray = sdk::cameraRay(cam, {0, 0, 1600, 800}, x, 400);
      const auto hits = rig->pickPixel(i, x, 400);
      if (!(ray.direction.z < 0) || hits.budgetExceeded ||
          hits.total != (pair.depth <= 2 ? 1u : 0u) ||
          rig->pickAll(ray).total != 1)
        return 1;
      // Express x as a function of forward depth, accounting for
      // the ray starting on the near plane instead of at the eye.
      slope[i] = ray.direction.x / -ray.direction.z;
      intercept[i] = ray.origin.x + ray.origin.z * slope[i];
    }
    const auto depth = (intercept[1] - intercept[0]) / (slope[0] - slope[1]);
    std::cout << pair.left - pair.right << " px disparity, " << depth << " m"
              << (depth > 2 ? " outside sample" : " accepted") << '\n';
    if (!(std::abs(depth - pair.depth) < .0001))
      return 1;
  }
  return 0;
}
