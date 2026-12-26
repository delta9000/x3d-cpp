// An illustrator ships a feather detail to a GLB viewer. Test whether
// moving past the eye spot changes its blue intensity as painted.
#include "Splats.hpp"
#include "x3d/sdk.hpp"

#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <utility>

namespace sdk = x3d::sdk;

int main() {
  for (bool complete : {true, false}) {
    // Only the X coefficient contributes. Even the zero-valued Y
    // coefficient must be supplied for a complete first degree.
    std::string art = R"(<X3D profile="Full" version="4.1"><Scene>
      <GaussianSplats positions="0 0 0" scales=".006 .01 .001" orientations="0 0 0 1"
        colorSpace="LIN_REC709_DISPLAY" opacities="1"
        sphericalHarmonicsDegree0Coef0="0 0 0"
        sphericalHarmonicsDegree1Coef1="0 0 0"
        sphericalHarmonicsDegree1Coef2="0 0 1" )";
    if (complete)
      art += R"(sphericalHarmonicsDegree1Coef0="0 0 0")";
    art += "/></Scene></X3D>";
    auto source = sdk::RuntimeSession::create(
        sdk::parseDocument(art, sdk::Encoding::XML));
    sdk::GltfWriteReport out;
    auto glb = sdk::writeGlb(source->extractor(), source->fullSnapshot().added,
                             {}, &out);
    auto *bytes = reinterpret_cast<const std::uint8_t *>(glb.data());
    auto loaded = sdk::importGltf({bytes, glb.size()}, "feather.glb", "", {});
    if (out.splats != 1 || loaded.report.emit.splats != 1)
      return 1;
    auto proof = sdk::RuntimeSession::create(std::move(loaded.document));
    auto frame = proof->fullSnapshot();
    if (frame.added.size() != 1)
      return 1;
    const auto &mesh = proof->extractor().item(frame.added.front()).mesh;
    if (!mesh || !mesh->splats || mesh->splats->count() != 1)
      return 1;
    const auto &spot = *mesh->splats;
    if (!spot.linearColor || spot.shDegree != int(complete))
      return 1;
    using x3d::runtime::extract::splatColor;
    auto left = splatColor(spot, 0, {.6f, 0, -.8f});
    auto right = splatColor(spot, 0, {-.6f, 0, -.8f});
    const double contrast = (right.z - left.z) / (right.z + left.z);
    std::cout << "Degree " << spot.shDegree << ", blue contrast "
              << 100 * contrast << "%\n";
    if (!(std::abs(contrast - (complete ? .586323 : 0)) < 1e-5 &&
          left.y == right.y))
      return 1;
  }
  return 0;
}
